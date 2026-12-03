# Fork changes and settings

This guide covers the changes in the `improvements` branch on top of upstream GemRB. Bug fixes apply automatically. Optional gameplay and interface changes are off unless you enable them. Build or install the fork with its matching plugins, GUI scripts, and data files; replacing only an upstream executable is not enough.

## How to enable an option

Add the exact `Name = value` lines to the `GemRB.cfg` you use for that game, with **no section header**. For a separate profile, launch with `gemrb -c /path/to/GemRB.cfg`. Restart GemRB after changing options, since some are read at startup. For example:

```ini
Share projected image spell consumption = 1
Use smoothed A-star pathfinding = 1
Head info flags = 3
```

Alternatively, close GemRB and edit its `gem-` prefixed game INI (for example, `gem-baldur.ini` for classic BG2). Put the same settings under `[Game Options]`. If the file exists in both `SavePath` and `GamePath`, GemRB reads the one in `SavePath`. `GemRB.cfg` overrides either game INI. Do not edit `override/<game>/gemrb.ini` or the shipped [`defaults.ini`](../../unhardcoded/shared/defaults.ini) to enable these settings.

Every option below is a `0`/`1` switch that defaults to `0`, except `Head info flags` (a bitmask) and `Ranger cleric spell setting` (three modes, default `1`). To turn a switch off, set it to `0` in the highest-priority file that defines it.

## Bug fixes and compatibility changes — always on

### HP, spells, and effects

- **Maximum HP:** Effects that adjust both maximum and current HP grant current HP only by the amount the maximum actually rises, once per application. Going from 40 to 50 maximum HP grants 10 current HP, not 50. A decrease grants no HP; the normal HP cap still applies. Max-only effects still leave current HP alone apart from the cap. Refreshing or loading an already-applied effect does not grant the bonus again. Remove `Max HP grants only the increase` from old configs: it is no longer read. The separate upstream `Maximum HP` setting still controls HP rolls at level-up. No effect-queue rewrite is needed.
- **Improved Invisibility:** Classic games receive the appropriate defense and saving-throw bonuses. They do not stack with themselves or double the saving-throw bonus supplied by BG2 Fixpack. Enhanced Editions, IWD2, and PST retain their own handling.
- **Spellbooks, sequencers, and contingencies:** Chargen offers spells only at levels the character can use; ordinary level-up uses the spells-known table separately from daily slots. Spell restoration respects book and level. Multiple stored sequencers use the correct payload, and a failed release consumes the sequencer rather than leaving an unlimited trigger. Contingencies avoid duplicate firing in the same tick and still get state checks when actors cannot move. The standard helplessness condition checks the actual Helpless state.
- Controlled non-party actors can create sequencers; this does not require shared Projected Image consumption. Instant projectiles of the same height resolve in cast order, including nested casts. The separate sequencer-speed override is only for players or mods that want to normalize projectile travel speed.
- In non-3E games, level drain lowers effective casting levels and suppresses class abilities above the drained level without rewriting base levels. Temporary additive ability bonuses stack on top of temporary effects that set a score.
- Follow-up effects are blocked if the damage hits a mirror image. Spells flagged to ignore line of sight can use their listed range. Instant spells cast at another target or at a point break invisibility like ordinary casts.
- **Targeting and protection:** Knock can target an eligible door or container at range without walking up to it or using the caster as a dummy target. Invisible corpses can be targeted for resurrection. The BG2 Wizard Eye can be selected while invisible, but cannot attack. A spell can protect against later casts of itself without blocking its initial application. Sanctuary breaks on qualifying actions, not on harmless point-targeted spells.
- **Effect lifetime:** Temporary stat and saving-throw effects do not leave permanent changes. Removal effects can cancel delayed matching effects without touching already-expired entries. Magic-weapon replacement clears the old removal timer; temporary familiar items are cleaned up correctly. Instant projectiles still work when no projectile is specified, without silently replacing missing custom projectiles. Classic Time Stop uses the engine's half-duration rule; `Use full Time Stop effect duration` is for data that deliberately expects otherwise.
- **Game-specific rules:** Fixes include classic IWD/Heart of Winter ranger attacks and class-based Strength/Cat’s Grace effects, PST Cloak of Warding absorption and critical-hit metadata, and BG2 Wish option selection and wild-mage caster-level rolls.
- Classic BG2 loads supported EE effect opcodes automatically where they do not conflict with a classic opcode number or name. Existing classic mappings and other games are unchanged.
- Areas with standard rest encounters check for an interruption once per hour: the [IESDP ARE format](https://gibberlings3.github.io/iesdp/file_formats/ie_formats/are_v1.htm#formAREAV1_0_Rest_Interruptions) defines the day and night probabilities **per hour**. If an encounter starts after some sleep, the game reports a partial rest. Icewind Dale's separate rest-spawn rules are unchanged. Items that recharge on rest also recharge in carried bags, without searching nested bags.

### Combat, characters, and inventory

- Dual- and multiclass level, kit, proficiency, and HP progression fixes; correct weapon-hand bonuses, backstab eligibility, two-handed style handling, launcher Strength flags, and attacks with a single weapon. The base attack bonus used for IWD2 modal feats no longer includes temporary effect bonuses.
- Attacks resolve at the swing's impact frame and recheck whether the target is still valid and in range. If damage is nullified before the weapon payload is launched, its follow-up effects do not fire. Hostile attacks and damage involving controlled characters can start combat immediately.
- Sleeping or otherwise prone actors do not stand up just to play a hit animation. Immobile or offscreen actors can finish dying, and death variables are set before corpse cleanup. Chunked or disintegrated bodies are hidden while scripted replacements get a chance to spawn. Petrification, imprisonment, and creature replacement no longer try to remove the final party member; one-member game-over handling is preserved.
- Fixes for trap detection and thief-skill modifiers, item destruction and replacement, item metadata and slot targeting, equipment-bar pagination, and stale weapon references. Corrects BG1 crossbow proficiency, short-race avatars and paper dolls in the classic Baldur’s Gate games, and fighter/thief weapon slots.
- The fallback action bar shows four weapon slots and initializes quick items. Quicksaves and autosaves are shown on the initial load page, along with the final save and ToB quicksave in BG2/BG2EE.
- At a merchant, double-click a carried bag in the inventory pane, select the contents to sell, then press Sell. Double-click a sellable bag entry to choose a quantity where the shop supports the quantity dialog. No backpack space is needed; gold is awarded only for items the merchant actually accepts.

### Movement, scripts, and engine stability

- Uses upstream pathfinding infrastructure and scheduling. The fork’s smoothed A* is optional on that infrastructure; it uses bounded searches around crowds and can return useful partial paths.
- Corrects scripted area travel, party selection after a group move, and action ordering during escape, dialogue, `ActionOverride`, and cutscenes. Matched script triggers record the actual triggering actor; a dying actor can match its own `Dead()` check. Paused actors do not move or regenerate through Time Stop.
- Active familiars also follow Player1's script-driven teleports, not just party transitions. Scripted pursuit can follow a target through an eligible exit. The engine uses a movement rate of 10 only if an animation has neither a rate table entry nor a usable walk cycle.
- Invisible controlled creatures can be selected on visible ground without making them legal targets for attacks or spells. BG2/BG2EE illusions can accept attack orders if their own restrictions allow it; Wizard Eye still cannot attack. Flying scenery birds ignore projectiles, and indoor bats have a selection circle.
- Scripted dialogue can find invisible actors and use projected images and simulacra as speakers for interactions such as Wish. Manual Talk breaks the speaker's invisibility but remains unavailable to clones. Morte's Litany does not overwrite the party's AI; the optional guard against *all* spell-driven AI overrides is broader.
- Fixes compiled-script parsing of blank or truncated records, animation and palette edge cases, empty embedded creatures, widescreen container controls, and dialogue hotkey leakage. Supports muted voice entries through `vcremap`, logs effect timing in dumps, and improves config discovery for renamed executables. Classic BG2 can proceed with an already-triggered manual Throne of Bhaal upgrade if the expansion is present.

## Optional settings

### Combat and equipment

| Setting | What enabling it changes |
| --- | --- |
| `All Weapons Backstab` | Ignores the weapon-eligibility check for backstabs. Positioning and other backstab requirements still apply. |
| `Strength Backstab` | Includes the weapon's Strength damage bonus in the classic backstab multiplier. Does not affect 3E sneak attack. |
| `Dual wielding with throwing weapons` | Allows one-handed throwing weapons in either hand. Bows and other launchers are still excluded. |
| `Dual wielding uses the shorter weapon range` | Approaches far enough to reach with both equipped weapons. Throwing-weapon pairs already use the shorter reach when the throwing option is enabled. |
| `Weapon styles for one-handed ranged attacks` | Allows single-weapon and sword-and-shield style bonuses with eligible one-handed ranged weapons. |
| `Extended weapon APR bonuses` | Applies weapon attacks-per-round tables to ranged weapons and zero-proficiency weapons as well. |
| `Two-handed quickslots with offhand equipped` | Lets you switch to a two-handed quickslot while keeping the offhand item in place for other weapon sets. |
| `Edit weapon slots while using magic weapons` | Lets you edit hand slots while a conjured weapon remains equipped; normal slot restrictions still apply. |
| `Use Unequipped Items` | Adds usable loose backpack items and items inside carried bags to the equipment action bar, after eligible equipped items. Use the ability as usual; charges are spent in the bag, without taking a backpack slot. Nested bags are not searched. |
| `Extra combat feedback` | Adds damage, healing, absorption, saving-throw and attack-roll details, plus additional damage and THAC0 information on the record screen. |

### Magic, spellbooks, and rest

| Setting | What enabling it changes |
| --- | --- |
| `Share projected image spell consumption` | Projected Image and its caster spend the original caster's spell charges and sequencers. The image still has its own spellbook and retains NoClone inventory and effect restrictions; this does not share the entire book or apply to Simulacrum. |
| `Consistent sequencer projectile speed` | Forces sequencer projectile speed to 30 instead of honoring each projectile's own speed. Instant cast order is fixed regardless; this changes projectile travel and is not needed to get the ordering fix. |
| `Memorize wizard spells in higher slots` | In the wizard spellbook, right-click a level tab or arrow to browse lower-level spells without changing the selected slot level. Memorize the lower-level spell into that higher slot. |
| `Sorcerers can repick spells` | Lets sorcerers replace known spells in the level-up spell-selection window. This does not grant more daily casts. |
| `Expanded BG2 spell selection` | For classic BG2 mods that add numbered `SPWI`/`SPPR` spells beyond the last slot listed for that level in `spells.2da`. Those files exist but the normal discovery loop never checks their numbers. Enable this to scan more numbers, or have the mod update `spells.2da` for normal discovery. Mark HLAs with flag `256` in `splspec.2da` to keep them out of the expanded pool. BGEE's `hidespl.2da` discovery does not use this option. |
| `Ranger cleric spell setting` | BG2 and BG2EE only: `0` limits ranger spells by ranger level; `1` keeps stock GemRB behavior; `2` also unlocks the broader spell access for dual classes. |
| `Reflect area spells` | Lets turning and absorption intercept area projectiles. [BG2's Spell Turning description](https://baldursgate.fandom.com/wiki/Spell_Turning) limits turning to directly targeted spells, so broader protection is opt-in. |
| `Mislead uses timed invisibility` | Replaces the decoy-maintained invisibility with a timed effect. The [classic BG2 spell description](https://lilura1.blogspot.com/2020/08/MISLEAD-Baldurs-Gate-2-BG2-Arcane-Spells-Mage-Bard-Sorcerer-Spells.html) says the caster gets Improved Invisibility and the decoy can be destroyed; it does not specify the invisibility refresh logic. The timed implementation changes when enemies can see the caster, so it remains opt-in. |
| `Stun and mindlessness trigger helpless contingencies` | Also lets stun, confusion, panic, charm, sleep, and feeblemind trigger the contingency even without the Helpless state. The [documented condition](https://gibberlings3.github.io/iesdp/opcodes/bg2tob.htm#op232) checks `STATE_HELPLESS`; broadening the trigger is optional. |
| `No aura taint outside of combat` | Lets party-controlled characters and summons use spells and items without waiting for their aura to clear outside combat. |
| `Use full Time Stop effect duration` | Uses the full encoded duration instead of the [original half-duration rule](https://gibberlings3.github.io/iesdp/opcodes/bg2tob.htm#op231). This is an override for differently authored data, not the Time Stop fix. Leave it off with BG2 Fixpack's doubled duration data. |

### Movement, exploration, and dialogue

| Setting | What enabling it changes |
| --- | --- |
| `Use smoothed A-star pathfinding` | Uses the fork’s smoothed A* strategy on upstream scheduling, with bounded crowd detours and useful partial routes when a full route cannot be found. |
| `Move summons between areas` | Includes selected temporary allies in eligible group area transitions. |
| `Expanded visual range checks` | By default, stealth checks and scripted `MoveToObjectUntilSee` use half of visual range; turning this on uses full range for those checks (including the observer's range for stealth). It also makes the around-caster modal spell radius use the standard visual range before halving it, rather than the caster's current vision. This changes when distant creatures affect stealth and scripted movement; original-engine parity has not been established. |
| `Larger Trapfinding Range` | Checks for traps and secret doors out to full visual range instead of half. |
| `Trap finding requires line of sight` | Adds a wall/line-of-sight check for floor and container traps on top of the normal distance check. Door detection is unchanged. Off, the distance check alone can find a trap across a wall. This stays optional because it changes which traps can be found, and original-engine parity has not been established. |
| `Alternate thief skill rolls` | Adds a random 0–9 to door lockpicking and trap skill checks. |
| `Dexterity modifies IWD2 lockpicking` | Applies the Dexterity modifier to Icewind Dale II lockpicking checks. |
| `Thief skills above 100` | Raises the Hide in Shadows, Detect Illusion and Set Traps caps to 255. |
| `Projected images explore` | Lets projected images reveal unexplored map areas. |
| `Summons keep their original sex` | Keeps the creature's authored sex and summon category and credits kill XP based on allegiance. This also changes which creatures count toward category-specific limits and which controlled allies grant XP, so it's not just a creature-data fix. |
| `Extended destroyed corpse cleanup grace` | Extends the automatic short cleanup grace for chunked or disintegrated actors to an in-game day. Use this for mods with unusually late scripted replacements; normal corpse cleanup does not need it. |
| `Protect party AI from spell overrides` | Blocks every spell-driven replacement of party AI, including explicitly authored overrides. The targeted fix for Morte's Litany applies independently. |

### Interface and saves

| Setting | What enabling it changes |
| --- | --- |
| `Highlight containers on tab` | Outlines visible containers while holding Tab. |
| `Head info flags` | One bitmask controls both the content and when it appears. `0` keeps the standard display. See the flag values below. |

Add the values you want. At least one of `1`, `2`, `4`, or `8` is required to enable the overlay.

| Value | Effect |
| ---: | --- |
| `1` | Show the actor's name. |
| `2` | Show HP or the NPC's health summary. |
| `4` | Show active spell effects. |
| `8` | Show the actor's ID. |
| `16` | Show the overlay on selected actors. |
| `32` | Toggle the overlay with Tab instead of holding Tab. |
| `64` | Show the overlay on hover instead of the actor tooltip. |
| `128` | Include visible non-party actors when using Tab. |
| `256` | Show numeric NPC HP rather than a health summary when HP is visible. |

For example, `Head info flags = 19` shows name and HP on selected actors and while holding Tab (`1 + 2 + 16`). If you used the separate head-info options, add their corresponding values (`16` through `256`) to your old `Head info flags` value, then delete the separate lines.

**Upstream `HP Over Head` is older than the fork overlay.** GemRB added it in [2012 (`c04afe9db`)](https://github.com/gemrb/gemrb/commit/c04afe9dbf445d78841f491cfeeced9dc954f8d1); the fork's overhead overhaul dates to 2024 (`747c8ff92`). Upstream's option periodically shows only current/max HP over persistent characters, without selection or hover controls. With the fork overlay off, Tab still uses the game's normal names/HP behavior. The fork overlay supports extra fields, visible NPCs, and selection or hover. Leave `HP Over Head` off if you only want the configurable overlay: normal floating messages, including upstream HP text, take precedence over it.

The upstream `3E Thief Sneak Attack` option remains independent of the fork’s backstab settings.

## Full change history

The sections above group related changes rather than repeating intermediate commits and later corrections. For the exact history and final diff against the rebase base:

```sh
git log --reverse --oneline 1900789bd..improvements
git diff --stat 1900789bd...improvements
```
