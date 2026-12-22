# New Horizons Resistance rules

This document records the integration contract of the combat statistics
introduced in 0.94.0-beta.23. The private design library's
`canon/game-design.md` defines the rule; the numbers live in game data and in the
captured magic rules, not here.

A battle uses these rules when its captured magic rules carry a valid
`resistance` block (`resistance::rulesActive`). Every new game captures the
shipped block from `config/newHorizonsMagic.json`. A battle without the block
keeps the older protection fold described in
[Magical damage reduction](MagicalDamageReduction.md).

## Statistics

- **Melee Attack** and **Ranged Attack** replace the single Attack of a creature.
  A shooter uses Ranged Attack when it shoots and Melee Attack in melee. Base
  values live in `Mods/new-horizons/Content/config/creatures/attackSkills.json`.
  No shooter takes a melee penalty.
- **Melee Resistance**, **Ranged Resistance** and **Magic Resistance** reduce
  damage of their kind by a percentage. All sources of one Resistance add up and
  the total is capped at 50%. Penetration then removes percentage points from the
  capped value, at most `penetrationCapBasisPoints` per hit.
- **Magic Shot** makes a creature's ranged attack magical: it is struck as if the
  target's Defense were `magicShotReferenceDefense`, and only Magic Resistance
  reduces it.
- **Spell Grounding N**: hero spells of level N or lower deal no damage to the
  bearer. Their other effects still apply. Grounding does not depend on
  Resistance.

Values are basis points throughout (5000 is 50%).

## Where the rule is read

`lib/battle/resistance/` is the only reader of the `RESISTANCE` and
`RESISTANCE_PENETRATION` bonus types:

- `ResistanceCollect` turns bonuses into sources and resolves sum, cap and
  penetration. `displayed()` is the value a creature shows.
- `ResistanceAttack` resolves physical attacks. `attackSources()` adds the
  sources that come with one attack (Skills, perks, Orders, specialties,
  stance, battlefield) from `ResistanceSources`.
- `ResistanceMagic` resolves one magical hit into a `MagicHitRecord`
  (used basis points, damage prevented, grounded). Spell, ability and delayed
  damage obtain their record through `lib/spells/MagicHitForCast`.
- `ResistanceBonusBridge` and `ResistanceMagicBridge` read the older protection
  bonus types at their final values. Content that still grants those types is
  converted to `RESISTANCE` grants during consolidation; until then the bridge
  is the one place that counts them.

`CI/check_damage_producers.py`, `CI/check_resistance_sources.py` and
`CI/check_magic_resistance_sources.py` keep every damage producer and every
reader of an older protection on record.

## Hostile effects

No spell is rejected outright and no rejection roll is drawn. Magic Resistance
weakens the hostile effects of a magical spell instead, by the rows of the
effect table (`config/newHorizonsResistanceEffects.json`):

- `numeric`: the listed values keep `100% - Magic Resistance` of their size;
- `onOff`: the duration keeps that share, rounded up, never below 1 round;
- `damageOverTime`: each tick is magical damage and meets Magic Resistance;
- `unaffected`: only immunity stops the effect.

The caster's Precise Casting removes `effectPenetrationBasisPoints` from the
Magic Resistance an effect meets; the Insistent floor keeps at least
`insistentFloorPercentByRank` of the effect. A new game is refused at start if a
hostile timed spell has no row.

## Replacements for former rolls

- **Mirror Scales** (any `MAGIC_MIRROR` bearer, `lib/spells/MirrorScales`): once
  per battle, the first hostile single-target hero spell cast on the bearer is
  turned onto the nearest enemy stack of the bearer (ties: lower unit id; war
  machines skipped). Area spells and Storm of Daggers are not turned, even when
  the bearer is the only stack they strike. A battle-long marker records the
  spent use.
- **Runic return** (`NATIVE_RESISTANCE_REFLECTION`, `lib/spells/RunicReturn`): the
  spell damage a bearer's Magic Resistance kept out, after every multiplier of
  the cast, is dealt to the nearest enemy stack as magical damage, reduced by
  that stack's Magic Resistance and never returned again. A stack the same cast
  could not hurt (an immunity or Spell Grounding) takes none of it.
- **Mana refund** (Conserved Formula, `lib/spells/ResistanceManaRefund`): a
  single-target cast returns the mana paid times the Magic Resistance it met,
  in percent, divided by `refundDivisor` (a quarter at the 50% cap), bounded by
  the refund room. A grounded damaging hit returns nothing.
- **Unshakable Faith** (`lib/battle/UnshakableFaithWard`): each Steadfast Soul
  prayer wards off the first hostile creature affliction it covers. A fresh
  prayer restores the ward.

The battle AI projects spells through the same cast resolver, so its forecasts
meet the same Resistance and Grounding as the cast.

## Acceptance

Verify the cap before penetration, additive sources, the effect floor of one
round, Grounding on hero spells only, the forecast equal to the damage dealt,
the creature window equal to the value used, and that nothing in a log or text
says a spell was resisted.
