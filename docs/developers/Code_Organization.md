# Code Organization

Keep each new file and function focused on one coherent responsibility, with a
clear name and a narrow interface. This is guidance for writing and reviewing
code; no tool enforces a size limit and no size records are kept.

## Where new rules go

Before implementing a feature, find the existing owner of its rules, state,
authoritative execution, presentation and AI valuation. Extend that component,
or add a small separate one, rather than growing a central file.

Do not add to the largest functions, the attack resolution
(`BattleActionProcessor::makeAttack`) and the AI's attack evaluation. They are
the remaining debt after the attack-code consolidation; new special cases there
undo it. Use the extension points below instead.

Shared deterministic rules belong in the shared library layer, so the
simulation, the AI and the interface ask one place. Authoritative RNG and state
changes stay in simulation execution. The interface owns interaction and
presentation; the AI owns candidate policies and utility.

## Perks and Skill ranks as data

A Skill rank or perk says what it grants in content; native code reads the
granted bonus, never the perk's name.

- **Perk rows** in `config/newHorizonsPerks.json` carry an `effects` map of
  bonus JSON. `validatePilotPerkRow` (`lib/nativeRules/PreparedPilotRules.cpp`)
  checks and prepares them, and `CGHeroInstance::updateSkillBonus`
  (`lib/mapObjects/CGHeroSkillBonuses.cpp`) grants them while the perk is
  active. Necromancy's Boneward and Graveplate are examples.
- **Skill rank rows** in `config/newHorizonsSkills.json` carry `effects` the same
  way. List an unlocked ability at every rank that has it.
- **Limiters** choose the creatures: `CREATURE_TYPE_LIMITER` with
  `includeUpgrades`, `FACTION_LIMITER`.
- **Generic bonus types.** When a rule needs native code, give it one bonus
  type whose subtype names the ability and whose value is its strength. Perks
  that strengthen it add to the same bonus. The rule reads
  `unit.valOfBonuses(type, subtype)`; it does not ask which perk the hero has.
- **Presentation.** Creature-window cards and their icons come from
  `config/bonuses.json` (`subtypeDescriptions`, `subtypeIcons`).
- Content is authored in `config/` and regenerated into
  `Mods/new-horizons/mod.json` with `tools/update-new-horizons-module.py`.

## Hero attributes in rules

A combat formula in C++ is written for a rating, 20 for each point of a New Horizons hero. It asks `heroAttributes::rating`
(`lib/entities/hero/HeroAttributeScale.h`) and never reads the attribute itself, so that the
scale those rules are written for is set in one place. Maximum Mana comes from
`knowledgeMana` beside it, by the captured magic rules. `CGHeroInstance::getEffectPower` and
`manaLimitForKnowledge` rate the attribute already: do
not rate their result again. Amounts in JSON are per point, and Orders and Faith count points
directly. Growth, item bonuses, map conditions, comparisons and
everything shown to the player stay in points. Attributes added for one cast are points
too; rate their sum once. Creatures have their own scale and are never multiplied. `CI/check_hero_attribute_reads.py`
finds direct reads and lists the reviewed ones with their reasons.

## Combat extension points

| Need | Where |
| --- | --- |
| Which blows an attack makes, and their order | `lib/battle/engagement/Engagement.h` and the engagement description |
| A reaction after a blow lands (Death Stare, Life Drain) | an `ON_COMBAT_EVENT` script row, run in `lib/combatScripts/nativeEvents/NativeAttackEvents.cpp`, followed by the walk in `engagement/EngagementEvents.cpp` |
| A chance rolled after a hit (after-hit spells) | `engagement/EngagementAfterHit.cpp` |
| State a landed blow leaves on attacker or victim | `strikeAftermath` (`lib/battle/StrikeAftermath.h`), including `primaryPlans` effect plans |
| Attacks of opportunity | `lib/battle/NewHorizonsOpportunityAttack.cpp` (`moverExempt`, `provokersOnLeave`); the server, the forecast, the AI and the outlines all read it |
| Health lost by a unit | `CUnitState::damage` (`lib/battle/CUnitState.cpp`); the walk and the AI forecast call it too |
| Creatures that died | the casualty seam in `lib/gameState/GameStatePackVisitor.cpp` (see `StrongholdArmyCasualties.h`) |
| Something at the start of an activation | `server/battles/BattleActivationEffects.cpp` |

A shared rule lives once in `lib/`; the server executes it, and the walk, the
AI and the interface ask the same function.

## Legacy patterns not to copy

- A perk check inside attack resolution: the Defend checks inside `makeAttack`
  in `server/battles/BattleActionProcessor.cpp`.
- A field in the damage payload per feature: per-perk fields of
  `DamageAttackInfo` in `lib/combatScripts/IDamageCalculatorScript.h`.
- A unit-state field per perk: the perk counters in `lib/battle/CUnitState.h`.
- Hard-coded creature keys: `maxPerRound` in
  `lib/battle/NewHorizonsOpportunityAttack.cpp`.
- A perk looked up by string where it is used: the Conscription check in
  `lib/mapObjects/DwellingRecruitmentCost.cpp`.
- Perk gating inside battle-result processing: the Necromancy flags in
  `server/battles/BattleResultProcessor.cpp`.
- A `has*()` function per perk: `hasSkirmisher` in `lib/battle/NewHorizonsArchery.h`.
- The interface recomputing a rule: a status panel repeating a formula the
  library owns.
- A Skill whitelist in a loader: `validatePilotRankRow` accepts `mechanics` only
  for two named Skills.
- A discount rounded per purchase: `applyRecruitGoldDiscount` in
  `DwellingRecruitmentCost.cpp`; a cumulative ledger, as Conscription's
  `quoteRecruitment`, makes buying one and then one cost the same as two.

## Changing existing code

Large existing files are debt to reduce when it helps the change at hand, not
a target to split for its own sake. Splitting by size alone adds files and
includes without reducing the number of places a rule lives. Prefer changes
that remove a copy of a rule.

Do not shorten code by compressing statements, deleting explanations or adding
forwarding layers. Keep useful names, comments and explicit execution order.

## Tests

Test behaviour: what the game does, not how its source text reads. Keep
deterministic state and packet comparisons separate from timing observations;
evaluate performance under the
[measurement protocol](../NH_PERFORMANCE_EXPERIMENT.md).
