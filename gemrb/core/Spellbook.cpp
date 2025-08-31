// SPDX-FileCopyrightText: 2003 Contributors to the GemRB project <https://gemrb.org>
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Spellbook.h"

#include "ActorMgr.h"
#include "GameData.h"
#include "Interface.h"
#include "PluginMgr.h"
#include "Spell.h"

#include "Logging/Logging.h"
#include "Scriptable/Actor.h"

namespace GemRB {

static bool SBInitialized = false;
static int NUM_BOOK_TYPES = 3;
static bool IWD2Style = false;

//spell header-->spell book type conversion (iwd2 is different)
static const ieWord spelltypes[NUM_SPELL_TYPES] = {
	IE_SPELL_TYPE_INNATE, IE_SPELL_TYPE_WIZARD, IE_SPELL_TYPE_PRIEST,
	IE_SPELL_TYPE_WIZARD, IE_SPELL_TYPE_INNATE, IE_SPELL_TYPE_SONG
};

Spellbook::Spellbook()
{
	if (!SBInitialized) {
		InitializeSpellbook();
	}
	spells.resize(NUM_BOOK_TYPES);

	if (IWD2Style) {
		innate = 1 << IE_IWD2_SPELL_INNATE;
	} else {
		innate = 1 << IE_SPELL_TYPE_INNATE;
	}
}

void Spellbook::InitializeSpellbook()
{
	if (!SBInitialized) {
		SBInitialized = true;
		if (core->HasFeature(GFFlags::HAS_SPELLLIST)) {
			NUM_BOOK_TYPES = NUM_IWD2_SPELLTYPES; //iwd2 spell types
			IWD2Style = true;
		} else {
			NUM_BOOK_TYPES = NUM_SPELLTYPES; //bg/pst/iwd1 spell types
			if (core->HasFeature(GFFlags::IWD_MAP_DIMENSIONS)) NUM_BOOK_TYPES++; // make iwd songs full members
			IWD2Style = false;
		}
	}
}

void Spellbook::ReleaseMemory()
{
	SBInitialized = false;
}

Spellbook::~Spellbook()
{
	ClearSpellInfo();
}

void Spellbook::CopyFrom(const Actor* source)
{
	if (source && &source->spellbook != this) {
		CopySpells(source->spellbook, false);
	}
}

void Spellbook::ShareProjectionConsumption(Spellbook& source)
{
	if (&source == this) return;
	if (!source.consumption) source.consumption = MakeHolder<ConsumptionState>();
	if (projectionBook && consumption == source.consumption && projectionLayout == consumption->layout) return;

	projectionBook = true;
	consumption = source.consumption;
	projectionLayout = consumption->layout;
	CopySpells(source, true);
}

bool Spellbook::SharesConsumptionWith(const Spellbook& other) const
{
	return consumption && consumption == other.consumption;
}

void Spellbook::CopySpells(const Spellbook& source, bool shareConsumption)
{
	spells.clear();
	spells.resize(NUM_BOOK_TYPES);
	ClearSpellInfo();

	auto cannotCopy = [](const ResRef& spellRef) {
		const int flags = gamedata->GetSpecialSpell(spellRef);
		return flags >= 0 && (flags & SpecialSpell::NoClone);
	};

	for (int t = 0; t < NUM_BOOK_TYPES; t++) {
		for (const auto& wm : source.spells[t]) {
			auto sm = MakeHolder<CRESpellMemorization>();
			spells[t].push_back(sm);
			sm->Level = wm->Level;
			sm->SlotCount = wm->SlotCount;
			sm->SlotCountWithBonus = wm->SlotCountWithBonus;
			sm->Type = wm->Type;
			if (shareConsumption) {
				if (auto originalPage = wm->projectionSource.lock()) sm->projectionSource = originalPage;
				else sm->projectionSource = wm;
			}
			for (const auto& known : wm->knownSpells) {
				if (!cannotCopy(known->SpellResRef)) sm->knownSpells.push_back(known);
			}
			for (const auto& memorized : wm->memorizedSpells) {
				if (cannotCopy(memorized->SpellResRef)) continue;
				sm->memorizedSpells.push_back(shareConsumption ? memorized : MakeHolder<CREMemorizedSpell>(*memorized));
			}
		}
	}

	sorcerer = source.sorcerer;
}

//ITEM, SPPR, SPWI, SPIN, SPCL
const int sections[] = { 3, 0, 1, 2, 2 };
// domain spells are of all types, so look them up in all cases
// ignore songs and shapes altogether
const int arcanetypes[] = { IE_IWD2_SPELL_BARD, IE_IWD2_SPELL_SORCERER, IE_IWD2_SPELL_WIZARD, IE_IWD2_SPELL_DOMAIN };
const int divinetypes[] = { IE_IWD2_SPELL_CLERIC, IE_IWD2_SPELL_DRUID, IE_IWD2_SPELL_PALADIN, IE_IWD2_SPELL_RANGER, IE_IWD2_SPELL_DOMAIN };
const int* const alltypes[2] = { divinetypes, arcanetypes };

int inline GetType(int spellid, unsigned int& bookcount, int& idx)
{
	int type = spellid / 1000;
	if (type > 4) {
		return -1;
	}
	if (IWD2Style) {
		if (type == 1) {
			// check divine
			idx = 0;
			bookcount = sizeof(divinetypes) / sizeof(int);
		} else if (type == 2) {
			// check arcane
			idx = 1;
			bookcount = sizeof(arcanetypes) / sizeof(int);
		} else if (type == 3) {
			type = IE_IWD2_SPELL_INNATE;
		}
	} else {
		type = sections[type];
		if (type >= NUM_BOOK_TYPES) {
			return -1;
		}
	}
	return type;
}

//flags bits
// 1 - unmemorize it
bool Spellbook::HaveSpell(int spellid, ieDword flags)
{
	int idx = -1;
	unsigned int bookcount;
	int type = GetType(spellid, bookcount, idx);
	if (type == -1) {
		return false;
	}

	spellid = spellid % 1000;

	if (idx == -1) {
		return HaveSpell(spellid, type, flags);
	} else {
		for (unsigned int book = 0; book < bookcount; book++) {
			if (HaveSpell(spellid, alltypes[idx][book], flags)) {
				return true;
			}
		}
	}
	return false;
}
bool Spellbook::HaveSpell(int spellid, int type, ieDword flags)
{
	unsigned int count = GetSpellLevelCount(type);
	for (unsigned int j = 0; j < count; j++) {
		auto sm = spells[type][j];
		for (const auto& ms : sm->memorizedSpells) {
			if (!ms->Flags) continue;
			if (atoi(ms->SpellResRef.c_str() + 4) != spellid) continue;

			if (!(flags & HS_DEPLETE)) return true;

			if (DepleteSpell(ms.get()) && (sorcerer & (1 << type))) {
				DepleteLevel(std::move(sm), ms->SpellResRef);
			}
			return true;
		}
	}
	return false;
}

//returns count of memorized spells of a given name/type
int Spellbook::CountSpells(const ResRef& resref, unsigned int type, int flag) const
{
	int i = type;
	int max = i + 1;
	int count = 0;

	if (resref.IsEmpty()) {
		return 0;
	}

	if (type == 0xffffffff) {
		i = 0;
		max = NUM_BOOK_TYPES;
	}

	while (i < max) {
		for (const auto& spellMemo : spells[i]) {
			for (const auto& spell : spellMemo->memorizedSpells) {
				if (spell->SpellResRef != resref) continue;

				if (flag || spell->Flags) {
					count++;
				}
			}
		}
		i++;
	}
	return count;
}

bool Spellbook::KnowSpell(int spellid) const
{
	int idx = -1;
	unsigned int bookcount;
	int type = GetType(spellid, bookcount, idx);
	if (type == -1) {
		return false;
	}
	spellid = spellid % 1000;

	if (idx == -1) {
		return KnowSpell(spellid, type);
	} else {
		for (unsigned int book = 0; book < bookcount; book++) {
			if (KnowSpell(spellid, alltypes[idx][book])) {
				return true;
			}
		}
	}
	return false;
}

bool Spellbook::KnowSpell(int spellid, int type) const
{
	for (unsigned int j = 0; j < GetSpellLevelCount(type); j++) {
		const CRESpellMemorization* sm = spells[type][j].get();
		for (const auto& knownSpell : sm->knownSpells) {
			if (atoi(knownSpell->SpellResRef.c_str() + 4) == spellid) {
				return true;
			}
		}
	}
	return false;
}

//if resref=="" then it is a knownanyspell
bool Spellbook::KnowSpell(const ResRef& resref, int type, int level) const
{
	auto SubKnowSpell = [&](int i) {
		for (const auto& spellMemo : spells[i]) {
			for (const auto& knownSpell : spellMemo->knownSpells) {
				if (level != -1 && knownSpell->Level != level) {
					continue;
				}
				if (knownSpell->SpellResRef != resref) {
					continue;
				}
				return true;
			}
		}
		return false;
	};

	if (type == -1) {
		for (int i = 0; i < NUM_BOOK_TYPES; i++) {
			if (SubKnowSpell(i)) return true;
		}
	} else {
		if (SubKnowSpell(type)) return true;
	}
	return false;
}

//if resref=="" then it is a haveanyspell
bool Spellbook::HaveSpell(const ResRef& resref, ieDword flags)
{
	for (int i = 0; i < NUM_BOOK_TYPES; i++) {
		for (const auto& sm : spells[i]) {
			for (const auto& ms : sm->memorizedSpells) {
				if (!ms->Flags) continue;
				if (ms->SpellResRef != resref) {
					continue;
				}

				if (!(flags & HS_DEPLETE)) return true;

				if (DepleteSpell(ms.get()) && (sorcerer & (1 << i))) {
					DepleteLevel(sm, ms->SpellResRef);
				}
				return true;
			}
		}
	}
	return false;
}

int Spellbook::GetTypes() const
{
	return NUM_BOOK_TYPES;
}

bool Spellbook::IsIWDSpellBook() const
{
	return IWD2Style;
}

unsigned int Spellbook::GetSpellLevelCount(int type) const
{
	assert(type < NUM_BOOK_TYPES);
	return (unsigned int) spells[type].size();
}

unsigned int Spellbook::GetTotalPageCount() const
{
	unsigned int total = 0;
	for (int type = 0; type < NUM_BOOK_TYPES; type++) {
		total += GetSpellLevelCount(type);
	}
	return total;
}

unsigned int Spellbook::GetTotalKnownSpellsCount() const
{
	unsigned int total = 0;
	for (int type = 0; type < NUM_BOOK_TYPES; type++) {
		unsigned int level = GetSpellLevelCount(type);
		while (level--) {
			total += GetKnownSpellsCount(type, level);
		}
	}
	return total;
}

unsigned int Spellbook::GetTotalMemorizedSpellsCount() const
{
	unsigned int total = 0;
	for (int type = 0; type < NUM_BOOK_TYPES; type++) {
		unsigned int level = GetSpellLevelCount(type);
		while (level--) {
			total += GetMemorizedSpellsCount(type, level, false);
		}
	}
	return total;
}

// returns the number of known spells of level (level+1)
unsigned int Spellbook::GetKnownSpellsCount(int type, unsigned int level) const
{
	if (type >= NUM_BOOK_TYPES || level >= GetSpellLevelCount(type))
		return 0;
	return (unsigned int) spells[type][level]->knownSpells.size();
}

void Spellbook::RemoveMemorization(const Holder<CRESpellMemorization>& sm, const ResRef& resRef)
{
	const auto& pages = spells[sm->Type];
	const auto end = !IWD2Style && sm->Type == IE_SPELL_TYPE_WIZARD ? pages.size() : sm->Level + 1;
	bool changed = false;
	for (size_t level = sm->Level; level < end; ++level) {
		auto& mem = pages[level]->memorizedSpells;
		const auto previousSize = mem.size();
		mem.erase(std::remove_if(mem.begin(), mem.end(), [&resRef](const auto& spell) {
			return spell->SpellResRef == resRef;
		}), mem.end());
		changed |= mem.size() != previousSize;
	}
	if (changed) MemorizationChanged();
}

bool Spellbook::RemoveBonusMemorizations(unsigned int type, unsigned int level, ieDword bonus)
{
	auto* page = GetSpellMemorization(type, level);
	size_t count = page->SlotCountWithBonus - page->SlotCount;
	if (!count || page->SlotCount >= page->memorizedSpells.size()) return false;
	count = std::min(count, page->memorizedSpells.size());
	if (bonus) count = std::min<size_t>(count, bonus);
	page->memorizedSpells.resize(page->memorizedSpells.size() - count);
	MemorizationChanged();
	return true;
}

//removes one instance of spell (from creknownspell)
bool Spellbook::RemoveSpell(const CREKnownSpell* spell)
{
	for (int i = 0; i < NUM_BOOK_TYPES; i++) {
		for (const auto& spellMemo : spells[i]) {
			for (auto ks = spellMemo->knownSpells.begin(); ks != spellMemo->knownSpells.end(); ++ks) {
				if (ks->get() == spell) {
					ResRef resRef = (*ks)->SpellResRef;
					spellMemo->knownSpells.erase(ks);
					RemoveMemorization(spellMemo, resRef);
					ClearSpellInfo();
					return true;
				}
			}
		}
	}
	return false;
}

//removes all instances of spellid (probably not needed)
//IWD2 clab files use it
void Spellbook::RemoveSpell(int spellid)
{
	int idx = -1;
	unsigned int bookcount;
	int type = GetType(spellid, bookcount, idx);
	if (type == -1) {
		return;
	}
	spellid = spellid % 1000;

	if (idx == -1) {
		RemoveSpell(spellid, type);
	} else {
		for (unsigned int book = 0; book < bookcount; book++) {
			RemoveSpell(spellid, alltypes[idx][book]);
		}
	}
}

void Spellbook::RemoveSpell(int spellid, int type)
{
	for (const auto& spellMemo : spells[type]) {
		for (auto ks = spellMemo->knownSpells.begin(); ks != spellMemo->knownSpells.end();) {
			if (atoi((*ks)->SpellResRef.c_str() + 4) != spellid) {
				++ks;
				continue;
			}
			const ResRef resRef = (*ks)->SpellResRef;
			ks = spellMemo->knownSpells.erase(ks);
			RemoveMemorization(spellMemo, resRef);
			ClearSpellInfo();
		}
	}
}

//removes spell from both memorized/book
void Spellbook::RemoveSpell(const ResRef& resRef, bool onlyknown)
{
	for (int type = 0; type < NUM_BOOK_TYPES; type++) {
		for (const auto& spellMemo : spells[type]) {
			for (auto ks = spellMemo->knownSpells.begin(); ks != spellMemo->knownSpells.end();) {
				if ((*ks)->SpellResRef != resRef) {
					++ks;
					continue;
				}
				ks = spellMemo->knownSpells.erase(ks);
				if (!onlyknown) RemoveMemorization(spellMemo, resRef);
				ClearSpellInfo();
			}
		}
	}
}

void Spellbook::SetBookType(int bt)
{
	sorcerer |= bt;
}

//returns the page group of the spellbook this spelltype belongs to
//psionics are stored in the mage spell list
//wizard/priest are trivial
//songs are stored elsewhere
//wildshapes are marked as innate, they need some hack to get stored
//in the right group
//the rest are stored as innate

int Spellbook::LearnSpell(const Spell* spell, int memo, unsigned int clsmsk, unsigned int kit, int level)
{
	auto spl = MakeHolder<CREKnownSpell>();
	spl->SpellResRef = spell->Name;
	spl->Level = 0;
	if (IWD2Style) {
		auto gm = GetImporter<ActorMgr>(IE_CRE_CLASS_ID);
		// is there an override (domain spells)?
		if (level == -1) {
			level = spell->SpellLevel - 1;
		}
		spl->Level = static_cast<ieWord>(level);
		// just use clsmsk directly as a book type if we passed it on
		// or if it has only one bit set by chance
		if (CountBits(clsmsk) == 1) {
			spl->Type = std::log2(clsmsk);
		} else {
			spl->Type = gm->FindSpellType(spell->Name, spl->Level, clsmsk, kit);
		}
		// only add memo and bail out if spell is already known
		// make sure the level and type match, so domain spells are handled properly
		// we should probably be idempotent like that in other games as well
		if (KnowSpell(spl->SpellResRef, spl->Type, level)) {
			int ret = MemorizeSpell(std::move(spl), memo);
			return ret ? spell->SpellLevel : 0;
		} // else learn normally
	} else {
		//not IWD2
		if (spell->SpellType < 6) {
			spl->Type = spelltypes[spell->SpellType];
			spl->Level = static_cast<ieWord>(std::max(1U, spell->SpellLevel) - 1);
		} else {
			spl->Type = IE_SPELL_TYPE_INNATE;
		}
	}

	bool ret = AddKnownSpell(std::move(spl), memo);
	if (!ret) {
		return 0;
	}
	return spell->SpellLevel; // return only the spell level (xp is based on xpbonus)
}

//if flg is set, it will be also memorized
bool Spellbook::AddKnownSpell(Holder<CREKnownSpell> spl, int flg)
{
	int type = spl->Type;
	if (type >= NUM_BOOK_TYPES) {
		return false;
	}
	unsigned int level = spl->Level;
	if (level >= GetSpellLevelCount(type)) {
		auto sm = MakeHolder<CRESpellMemorization>();
		sm->Type = (ieWord) type;
		sm->Level = (ieWord) level;
		sm->SlotCount = sm->SlotCountWithBonus = 0;
		if (!AddSpellMemorization(std::move(sm))) {
			return false;
		}
	}

	auto GetSpellName = [](const ResRef& spellRef) {
		const Spell* spell = gamedata->GetSpell(spellRef, true);
		return core->GetString(spell->SpellName);
	};

	// bg2 was the only one that complicated by storing them in descending spell name order
	// this only comes into play when learning in-game, since CREImporter preserves order
	if (core->HasFeature(GFFlags::ORDERED_KNOWN_SPELLS)) {
		auto& knownSpells = spells[type][level]->knownSpells;
		auto pos = knownSpells.begin();
		String newSpellName = GetSpellName(spl->SpellResRef);
		while (pos != knownSpells.end()) {
			String curName = GetSpellName((*pos)->SpellResRef);
			if (newSpellName.compare(curName) > 0) {
				break;
			}
			++pos;
		}
		knownSpells.insert(pos, spl);
	} else {
		spells[type][level]->knownSpells.push_back(spl);
	}
	if (1 << type == innate || type == IE_IWD2_SPELL_SONG || type == IE_SPELL_TYPE_SONG) {
		spells[type][level]->SlotCount++;
		spells[type][level]->SlotCountWithBonus++;
	}
	if (flg) {
		MemorizeSpell(std::move(spl), true);
	}
	return true;
}

Holder<CREKnownSpell> Spellbook::GetKnownSpell(int type, unsigned int level, unsigned int index) const
{
	if (type >= NUM_BOOK_TYPES || level >= GetSpellLevelCount(type)) {
		return nullptr;
	}
	if (index >= spells[type][level]->knownSpells.size()) {
		return nullptr;
	}
	return spells[type][level]->knownSpells[index];
}

unsigned int Spellbook::GetMemorizedSpellsCount(int type, bool real) const
{
	unsigned int count = 0;
	for (const auto& spellMemo : spells[type]) {
		if (!real) {
			count += (unsigned int) spellMemo->memorizedSpells.size();
			continue;
		}

		for (const auto& memorized : spellMemo->memorizedSpells) {
			if (memorized->Flags) count++;
		}
	}
	return count;
}

unsigned int Spellbook::GetMemorizedSpellsCount(int type, unsigned int level, bool real) const
{
	if (type >= NUM_BOOK_TYPES) return 0;
	if (level >= GetSpellLevelCount(type)) return 0;

	if (real) {
		unsigned int count = 0;
		for (const auto& memorized : spells[type][level]->memorizedSpells) {
			if (memorized->Flags) count++;
		}
		return count;
	}
	return (unsigned int) spells[type][level]->memorizedSpells.size();
}

unsigned int Spellbook::GetMemorizedSpellsCount(const ResRef& name, int type, bool real) const
{
	if (type >= NUM_BOOK_TYPES)
		return 0;
	int t;
	if (type < 0) {
		t = NUM_BOOK_TYPES - 1;
	} else {
		t = type;
	}

	int j = 0;
	while (t >= 0) {
		for (const auto& spellMemo : spells[t]) {
			for (const auto& cms : spellMemo->memorizedSpells) {
				if (cms->SpellResRef != name) continue;
				if (!real || cms->Flags) j++;
			}
		}
		if (type >= 0) break;
		t--;
	}
	return j;
}

CREMemorizedSpell* Spellbook::GetMemorizedSpell(int type, unsigned int level, unsigned int index) const
{
	if (type >= NUM_BOOK_TYPES || level >= GetSpellLevelCount(type)) {
		return nullptr;
	}
	if (index >= spells[type][level]->memorizedSpells.size()) {
		return nullptr;
	}
	return spells[type][level]->memorizedSpells[index].get();
}

//creates a spellbook level
bool Spellbook::AddSpellMemorization(Holder<CRESpellMemorization> sm)
{
	if (sm->Type >= NUM_BOOK_TYPES) {
		return false;
	}
	auto s = &spells[sm->Type];
	//when loading, level starts on 0
	unsigned int level = sm->Level;
	if (level > MAX_SPELL_LEVEL) {
		return false;
	}

	while (s->size() < level) {
		// this code previously added NULLs, leading to crashes,
		// so this is an attempt to make it not broken
		auto newsm = MakeHolder<CRESpellMemorization>();
		newsm->Type = sm->Type;
		newsm->Level = (ieWord) s->size();
		newsm->SlotCount = newsm->SlotCountWithBonus = 0;
		s->push_back(std::move(newsm));
	}

	// only add this one if necessary
	assert(s->size() == level);
	s->push_back(std::move(sm));
	return true;
}

// apply the (wisdom) bonus on all spell levels for type
void Spellbook::BonusSpells(int type, int abilityLevel)
{
	const auto& bonuses = gamedata->GetBonusSpells(abilityLevel);
	if (bonuses.empty() || bonuses[0] == 0) return;

	unsigned int level = GetSpellLevelCount(type);
	assert(level <= bonuses.size());
	for (unsigned int i = 0; i < level; i++) {
		CRESpellMemorization* sm = GetSpellMemorization(type, i);
		// don't give access to new spell levels through these boni
		if (sm->SlotCountWithBonus) {
			sm->SlotCountWithBonus += bonuses[i];
		}
	}
}

//call this in every ai cycle when recalculating spell bonus
//TODO:add in wisdom bonus here
void Spellbook::ClearBonus()
{
	for (int type = 0; type < NUM_BOOK_TYPES; type++) {
		int level = GetSpellLevelCount(type);
		for (int i = 0; i < level; i++) {
			CRESpellMemorization* sm = GetSpellMemorization(type, i);
			sm->SlotCountWithBonus = sm->SlotCount;
		}
	}
}

CRESpellMemorization* Spellbook::GetSpellMemorization(unsigned int type, unsigned int level)
{
	if (type >= (unsigned int) NUM_BOOK_TYPES) {
		return nullptr;
	}

	Holder<CRESpellMemorization> sm;
	if (level >= GetSpellLevelCount(type)) {
		sm = MakeHolder<CRESpellMemorization>();
		sm->Type = (ieWord) type;
		sm->Level = (ieWord) level;
		sm->SlotCount = sm->SlotCountWithBonus = 0;
		if (!AddSpellMemorization(sm)) {
			return nullptr;
		}
		assert(sm == spells[type][level]);
	} else {
		sm = spells[type][level];
	}
	return sm.get();
}
//if bonus is not set, then sets the base value (adjusts bonus too)
//if bonus is set, then sets only the bonus
//if the bonus value is 0, then the bonus is double base value
//bonus is cumulative, but not saved
void Spellbook::SetMemorizableSpellsCount(int Value, int type, unsigned int level, bool bonus)
{
	if (type >= NUM_BOOK_TYPES) {
		return;
	}

	CRESpellMemorization* sm = GetSpellMemorization(type, level);
	if (bonus) {
		if (!Value) {
			Value = sm->SlotCountWithBonus;
		}
		// if can't cast w/o a bonus then can't cast at all!
		if (sm->SlotCount) {
			sm->SlotCountWithBonus = (ieWord) (sm->SlotCountWithBonus + Value);
		}
	} else {
		int oldBonus = sm->SlotCountWithBonus - sm->SlotCount;
		sm->SlotCount = (ieWord) Value;
		sm->SlotCountWithBonus = (ieWord) (Value + oldBonus);
	}
}

int Spellbook::GetMemorizableSpellsCount(int type, unsigned int level, bool bonus) const
{
	if (type >= NUM_BOOK_TYPES || level >= GetSpellLevelCount(type))
		return 0;
	auto sm = spells[type][level];
	if (bonus)
		return sm->SlotCountWithBonus;
	return sm->SlotCount;
}

bool Spellbook::MemorizeSpell(Holder<CREKnownSpell> spell, bool usable, int slotLevel)
{
	const ieWord spellType = spell->Type;
	if (slotLevel == -1) slotLevel = spell->Level;
	if (slotLevel < spell->Level || static_cast<unsigned int>(slotLevel) >= GetSpellLevelCount(spellType)) return false;
	if (slotLevel != spell->Level &&
	    (IWD2Style || spellType != IE_SPELL_TYPE_WIZARD || (sorcerer & (1 << spellType)) ||
	     !core->GetDictionary().Get("Memorize wizard spells in higher slots", 0))) return false;

	CRESpellMemorization* sm = spells[spellType][slotLevel].get();
	if (sm->SlotCountWithBonus <= sm->memorizedSpells.size() && !(innate & (1 << spellType))) {
		//it is possible to have sorcerer type spellbooks for any spellbook type
		if (!(sorcerer & (1 << spellType)))
			return false;
	}

	auto memSpl = MakeHolder<CREMemorizedSpell>();
	memSpl->SpellResRef = spell->SpellResRef;
	memSpl->Flags = usable ? 1 : 0;

	sm->memorizedSpells.push_back(std::move(memSpl));
	MemorizationChanged();
	return true;
}

bool Spellbook::UnmemorizeSpell(const CREMemorizedSpell* spell)
{
	for (int i = 0; i < NUM_BOOK_TYPES; i++) {
		for (const auto& spellMemo : spells[i]) {
			for (auto s = spellMemo->memorizedSpells.begin(); s != spellMemo->memorizedSpells.end(); ++s) {
				if (s->get() == spell) {
					spellMemo->memorizedSpells.erase(s);
					MemorizationChanged();
					return true;
				}
			}
		}
	}

	return false;
}

bool Spellbook::UnmemorizeSpell(const ResRef& spellRef, bool deplete, uint8_t flags)
{
	for (int type = 0; type < NUM_BOOK_TYPES; type++) {
		for (const auto& sm : spells[type]) {
			for (auto s = sm->memorizedSpells.begin(); s != sm->memorizedSpells.end(); ++s) {
				if (spellRef != (*s)->SpellResRef) {
					continue;
				}
				// only depleted?
				if (flags == 1 && (*s)->Flags != 0) {
					continue;
				}
				// only non-depleted?
				if (flags == 2 && (*s)->Flags == 0) {
					continue;
				}

				if (deplete) {
					DepleteSpell(s->get());
				} else {
					sm->memorizedSpells.erase(s);
					MemorizationChanged();
				}
				return true;
			}
		}
	}

	return false;
}

//bitfield disabling type: 1 - mage, 2 - cleric etc
//level: if set, then finds that level only
CREMemorizedSpell* Spellbook::FindUnchargedSpell(int type, int level) const
{
	int mask = 1;

	for (int i = 0; i < NUM_BOOK_TYPES; i++) {
		if (type & mask) {
			mask <<= 1;
			continue;
		}
		mask <<= 1;
		for (const auto& spellMemo : spells[i]) {
			if (level && (spellMemo->Level != level - 1)) {
				continue;
			}

			for (auto spell : spellMemo->memorizedSpells) {
				if (spell->Flags != 0) continue;
				return spell.get();
			}
		}
	}
	return nullptr;
}

//creates sorcerer style memory for the given spell type
void Spellbook::CreateSorcererMemory(int type)
{
	for (auto spellMemo : spells[type]) {
		// The original caster owns the layout of a projected sorcerer page.
		if (auto source = spellMemo->projectionSource.lock()) {
			for (const auto& memorized : source->memorizedSpells) ChargeSpell(memorized.get());
			continue;
		}
		spellMemo->memorizedSpells.clear();
		for (const auto& ck : spellMemo->knownSpells) {
			size_t cnt = spellMemo->SlotCountWithBonus;
			while (cnt--) {
				MemorizeSpell(ck, true);
			}
		}
	}
	MemorizationChanged();
}

void Spellbook::ChargeAllSpells()
{
	int j = 1;
	for (int i = 0; i < NUM_BOOK_TYPES; j += j, i++) {
		//this spellbook page type is sorcerer-like
		if (sorcerer & j) {
			CreateSorcererMemory(i);
			continue;
		}

		for (const auto& spellMemo : spells[i]) {
			for (const auto& memorizedSpell : spellMemo->memorizedSpells) {
				ChargeSpell(memorizedSpell.get());
			}
		}
	}
}

//unmemorizes the highest level spell possible
//returns true if successful
bool Spellbook::DepleteSpell(int type)
{
	if (type >= NUM_BOOK_TYPES) {
		return false;
	}
	size_t j = GetSpellLevelCount(type);
	while (j--) {
		auto sm = spells[type][j];

		for (const auto& spell : sm->memorizedSpells) {
			if (!DepleteSpell(spell.get())) continue;

			if (sorcerer & (1 << type)) {
				DepleteLevel(std::move(sm), spell->SpellResRef);
			}
			return true;
		}
	}
	return false;
}

void Spellbook::DepleteLevel(Holder<CRESpellMemorization> sm, const ResRef& except) const
{
	// An excluded spell may still spend the original sorcerer's shared level charge.
	if (auto source = sm->projectionSource.lock()) sm = std::move(source);

	ResRef last;

	for (const auto& cms : sm->memorizedSpells) {
		//sorcerer spells are created in orderly manner
		if (cms->Flags && last != cms->SpellResRef && except != cms->SpellResRef) {
			last = cms->SpellResRef;
			cms->Flags = 0;
		}
	}
}

bool Spellbook::DepleteSpell(int type, unsigned int page, unsigned int slot)
{
	bool ret;

	if (NUM_BOOK_TYPES <= type) {
		return false;
	}
	if (spells[type].size() <= page) {
		return false;
	}
	auto sm = spells[type][page];
	if (sm->memorizedSpells.size() <= slot) {
		return false;
	}

	CREMemorizedSpell* cms = sm->memorizedSpells[slot].get();
	ret = DepleteSpell(cms);
	if (ret && (sorcerer & (1 << type))) {
		DepleteLevel(std::move(sm), cms->SpellResRef);
	}

	return ret;
}

bool Spellbook::ChargeSpell(CREMemorizedSpell* spl)
{
	spl->Flags = 1;
	InvalidateSharedCharges();
	return true;
}

void Spellbook::ChargeSpell(const ResRef& spellRef, int type)
{
	for (const auto& spellMemo : spells[type]) {
		for (const auto& memorizedSpell : spellMemo->memorizedSpells) {
			if (memorizedSpell->SpellResRef == spellRef) {
				ChargeSpell(memorizedSpell.get());
				break;
			}
		}
	}
}

bool Spellbook::DepleteSpell(CREMemorizedSpell* spl)
{
	if (spl->Flags) {
		spl->Flags = 0;
		InvalidateSharedCharges();
		return true;
	}
	return false;
}

void Spellbook::ClearSpellInfo()
{
	spellinfo.clear();
	customSpellInfo = false;
	if (consumption) spellInfoRevision = consumption->charges;
}

void Spellbook::InvalidateSharedCharges()
{
	if (consumption) ++consumption->charges;
	ClearSpellInfo();
}

void Spellbook::MemorizationChanged()
{
	if (consumption && !projectionBook) ++consumption->layout;
	ClearSpellInfo();
}

void Spellbook::EnsureSpellInfo()
{
	if (spellinfo.empty() || (!customSpellInfo && consumption && spellInfoRevision != consumption->charges)) {
		GenerateSpellInfo();
	}
}

bool Spellbook::GetSpellInfo(SpellExtHeader& array, int type, int startindex)
{
	EnsureSpellInfo();
	for (const auto& extHeader : spellinfo) {
		if (!(type & (1 << extHeader->type))) {
			continue;
		}
		if (startindex > 0) {
			startindex--;
			continue;
		}
		array = *extHeader.get();
		return true;
	}
	return false;
}

// returns the size of spellinfo vector, if type is nonzero it is used as filter
// for example type==1 lists the number of different mage spells
unsigned int Spellbook::GetSpellInfoSize(int type)
{
	EnsureSpellInfo();
	size_t i = spellinfo.size();
	if (!type) {
		return (unsigned int) i;
	}
	unsigned int count = 0;
	while (i--) {
		if (1 << (spellinfo[i]->type) & type) {
			count++;
		}
	}
	return count;
}

//type = 0 means any type
int Spellbook::FindSpellInfo(SpellExtHeader& array, const ResRef& spellName, unsigned int type)
{
	EnsureSpellInfo();
	int offset = 0;
	for (unsigned int i = 0; i < spellinfo.size(); i++) {
		// take the offset into account, since we need per-type indices
		if (type && !(1 << (spellinfo[i]->type) & type)) {
			offset++;
			continue;
		}
		if (spellName != spellinfo[i]->spellName) continue;
		array = *spellinfo[i].get();
		return i - offset + 1;
	}
	return 0;
}

Holder<SpellExtHeader> Spellbook::FindSpellInfo(unsigned int level, unsigned int type, const ResRef& spellname) const
{
	size_t i = spellinfo.size();
	while (i--) {
		if (spellinfo[i]->level != level) continue;
		if (spellinfo[i]->type != type) continue;
		if (spellinfo[i]->spellName == spellname) {
			return spellinfo[i];
		}
	}
	return nullptr;
}

void Spellbook::AddSpellInfo(unsigned int sm_level, unsigned int sm_type, const ResRef& spellname, unsigned int idx)
{
	const Spell* spl = gamedata->GetSpell(spellname, true);
	if (!spl)
		return;
	if (spl->ext_headers.size() < 1)
		return;

	ieDword level = 0;
	Holder<SpellExtHeader> seh = FindSpellInfo(sm_level, sm_type, spellname);
	if (seh) {
		seh->count++;
		return;
	}

	seh = MakeHolder<SpellExtHeader>();
	spellinfo.push_back(seh);

	seh->spellName = spellname;
	size_t ehc = 0;

	for (; ehc < spl->ext_headers.size() - 1; ++ehc) {
		if (level < spl->ext_headers[ehc + 1].RequiredLevel) {
			break;
		}
	}

	const SPLExtHeader* ext_header = &spl->ext_headers[ehc];
	seh->headerindex = ehc;
	seh->level = sm_level;
	seh->type = sm_type;
	seh->slot = idx;
	seh->count = 1;
	seh->SpellForm = ext_header->SpellForm;
	seh->memorisedIcon = ext_header->memorisedIcon;
	seh->Target = ext_header->Target;
	seh->TargetNumber = ext_header->TargetNumber;
	seh->Range = ext_header->Range;
	seh->Projectile = ext_header->ProjectileAnimation;
	seh->CastingTime = (ieWord) ext_header->CastingTime;
	seh->strref = spl->SpellName;
	gamedata->FreeSpell(spl, spellname, false);
}

void Spellbook::SetCustomSpellInfo(const std::vector<ResRef>& data, const ResRef& spell, int type)
{
	ClearSpellInfo();
	customSpellInfo = true;
	if (!data.empty()) {
		for (const auto& datum : data) {
			AddSpellInfo(0, 0, datum, -1);
		}
		return;
	}

	//if data is not set, use the known spells list to set up the spellinfo list
	for (int i = 0; i < NUM_BOOK_TYPES; i++) {
		if (!((1 << i) & type)) continue;

		for (const auto& spellMemo : spells[i]) {
			for (const auto& slot : spellMemo->knownSpells) {
				if (!slot) continue;
				// skip the spell itself
				if (slot->SpellResRef == spell) continue;

				AddSpellInfo(spellMemo->Level, spellMemo->Type, slot->SpellResRef, -1);
			}
		}
	}
}

// grouping the castable spells
void Spellbook::GenerateSpellInfo()
{
	ClearSpellInfo(); //just in case
	for (int i = 0; i < NUM_BOOK_TYPES; i++) {
		for (const auto& spellMemo : spells[i]) {
			for (unsigned int k = 0; k < spellMemo->memorizedSpells.size(); k++) {
				const auto slot = spellMemo->memorizedSpells[k];
				if (!slot)
					continue;
				if (!slot->Flags)
					continue;
				AddSpellInfo(spellMemo->Level, spellMemo->Type, slot->SpellResRef, k);
			}
		}
	}
}

std::string Spellbook::dump(bool print) const
{
	std::string buffer;
	buffer.append("SPELLBOOK:\n");
	for (int i = 0; i < NUM_BOOK_TYPES; i++) {
		for (const auto& spellMemo : spells[i]) {
			if (!spellMemo->knownSpells.empty()) {
				buffer.append(" Known spells:\n");
			}
			int idx = 0;
			for (const auto& knownSpell : spellMemo->knownSpells) {
				if (!knownSpell) continue;
				AppendFormat(buffer, " {:2d}: {} L: {} T: {}\n", idx, knownSpell->SpellResRef, knownSpell->Level, knownSpell->Type);
				idx++;
			}

			if (!spellMemo->memorizedSpells.empty())
				buffer.append(" Memorized spells:\n");
			idx = 0;
			for (const auto& memorizedSpell : spellMemo->memorizedSpells) {
				if (!memorizedSpell) continue;
				AppendFormat(buffer, " {:2d}: {} {:#x}\n", idx, memorizedSpell->SpellResRef, memorizedSpell->Flags);
				idx++;
			}
		}
	}
	if (print) Log(DEBUG, "Spellbook", "{}", buffer);
	return buffer;
}

}
