# Curated New Horizons content

SPDX-License-Identifier: GPL-2.0-or-later

This is internal edition content, not a player-managed mod collection. Runtime
artwork is original CC0 geometry; editable sources and provenance are in
`assets/new-horizons/`. Referenced Heroes III resources remain purchaser-supplied.

## Sound credits

Order sound effects (`Content/Sounds/nh_order_*.wav`) are edited from
CC0 1.0 recordings (<https://creativecommons.org/publicdomain/zero/1.0/>).
With thanks to roemergruft for "Viking Horn in D"
(<https://freesound.org/people/roemergruft/sounds/704440/>), heard in Second Wind.

## Hero-development preview

New games now snapshot provisional primary profiles for all 18 core classes:
starting ratings use 20/15/10/5 and class growth totals ten points per level.
Primary growth is deterministic: every level grants the hero class's fixed
four-attribute vector. Skills do not add probabilistic primary-stat points, and
there is no level-10 growth transition. Knowledge supplies base mana;
spell-power terms use the saved divisor. Expanded Attack/Defense ratings do not
blindly increase creature statistics. The read-only growth panel distinguishes
base/total ratings, proposed class growth and actual last-level gains.

Ordinary Linux testing verified equipment changes, quest XP, four-gain level-up,
save/restart and a subsequent turn. Legacy saves retain their saved rules and
omit the growth entry. These are not native Windows gameplay or full-redesign
acceptance claims. Post-Expert masteries and the unimplemented new spell roster
remain subsequent work. New games snapshot the complete standard-faction
Core/Elite/Champion classification and expose it in recruitment presentation;
individual mechanics that consume those categories are tracked separately.

## Capability preview (0.4)

New games save canonical Leadership and trained Siege rules. Each class has its
own starting Leadership and fixed per-level growth. Every army slot is checked
independently: maximum stack size is the hero's Leadership divided by that
creature's requirement, rounded down. There is no shared army-wide budget and no
Leadership movement penalty. Default new-game rules keep ordinary upgrades at
the base form's per-creature Leadership requirement; older saves retain their
captured requirements. Oversized recruitment and transfers are rejected.
Artillery supplies a saved 1/2/3/4 base-damage multiplier for an eligible owned
ballista; this is not a universal final-damage guarantee or new mastery rank.

The read-only panel supports primary-only, capability-only, both and neither saved
identities without adopting absent rules from the installed module. Guarded Linux
journeys verified these states, reversible transfers, actual save/reload and daily
movement refresh, human ballista shots and actual combat-AI shots. They do not
establish native Windows gameplay or all AI/formula/driver paths. The private test
binaries are not distribution candidates. Published growth previews stay frozen.

`--hero-preview-output` still produces a separate 0.3 primary-only module;
`--capability-only-control-output` produces an explicitly labelled diagnostic with
primary growth disabled. Neither flag overwrites a live or frozen module.

## Six-school foundation

`tools/update-new-horizons-module.py` generates metadata from canonical
`config/newHorizons{Combat,Magic,Schools,Skills,Heroes,Capabilities,Perks}.json`. Do not edit the inline copy.
The six-school increment requires its matching runtime, serialization and UI;
source data or image generation alone is not a gameplay acceptance result.

The active snapshot (module 0.9.0; magic ruleset v2) classifies all 69 existing
common hero spells. Titan's Bolt and creature-only abilities/triggers retain their
special handling. Magic Arrow remains the real Sorcery level-1 spell and is the
first enhanced spell: its saved direct-damage row is `{base: 20,
powerCoefficient: 20}`, and the native cast path exposes the detailed
Spell-Power-based Overcharge choice. The optional Overcharge Mana surcharge is
deliberate investment and is not reduced by Wisdom. The planned fictional spell
roster—including `new-horizons:magicMissile`—is not registered. New spells/effects,
qualitative masteries and additional secondary-attribute development are
subsequent work. Creature tiers are replaced in New Horizons presentation by
the saved Core/Elite/Champion classification while legacy games retain their
ordinary tier labels.

The module also carries the complete planned registry of ten perks for each of
the 31 canonical Skills. Registry presence establishes stable saved identity and
validation data only; it does not claim that perk selection or effects are active.

Six new school skills provide actual Basic/Advanced/Expert school bonuses, with
provisional acquisition weights Might 2 / Magic 6. These ranks are not the later
one-of-three post-Expert mastery choices. New-game starting skill migration is
explicitly provisional: Air to Sorcery, Fire to Havoc, Water to Light and Earth to
Nature. Authored school rewards/requirements and spell filters also use the
saved game's mapping. Saved legacy games must not receive the conversion or
new eligibility.

Where the design explicitly gives an existing spell's tier, the snapshot supplies
that tier and provisional costs by rank (none/basic/advanced/expert):

| Tier | Costs |
| --- | --- |
| 1 | 4 / 4 / 3 / 3 |
| 2 | 8 / 8 / 6 / 6 |
| 3 | 12 / 12 / 10 / 10 |
| 4 | 16 / 16 / 13 / 13 |
| 5 | 22 / 22 / 18 / 18 |

Other existing spells retain their original tier/cost definitions for this
increment. Scaled primary attributes and spell-specific power coefficients are
not established by these cost overrides. Numerical balance remains deferred.

## Deliberately visible provisional choices

- Necropolis uses Shadow/Chaos provisionally; the supplied table instead listed
  Shadow/Sorcery. Fortress uses Nature/Shadow provisionally because its table's
  minor-school cell was blank. Both records carry `provisional: true`.
- Blind belongs to **both Shadow and Chaos** for now: its list placement and the
  school-description prose disagree. This is not a settled exclusive assignment.
- Existing elemental summons belong to Nature and Havoc. The original elemental
  affinities remain relevant to existing artifacts/protections; classification
  does not globally rewrite the underlying spell objects.
- Mage Guild major/minor weights are provisionally 3/1. Authored obligatory spells
  and legacy saves require their existing compatibility behavior.
- Remaining existing-spell assignments are provisional semantic mappings, not a
  claim that the supplied document enumerated every original spell.

New games store versioned rules; installed metadata must not reinterpret saved
worlds. Ordinary preset activation, actual native rules and saved-state checks,
AI behavior, and independent rendered/input journeys are separate required gates.
