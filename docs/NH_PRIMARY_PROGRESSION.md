# Versioned primary-attribute progression

The shipped profile format is defined by config/newHorizonsHeroes.json, its schema
and shared hero-rule validation. The detailed class table and design rationale
live in the private
[canon](https://github.com/thegandalf196/new-horizons-docs/blob/main/canon/game-design.md);
selected legacy rationale is indexed
[privately](https://github.com/thegandalf196/new-horizons-docs/blob/main/proposals/legacy-amendments.md#primary-progression-design-record).
The generated curated module must match the authored JSON. Resolving installed
profiles for a new hero does not replace a profile already captured in a save.

## Saved profile contract

Each class profile may carry progressionVersion with starting and growth vectors,
in Attack / Defense / Spell Power / Knowledge order.

- Missing version or version 1 retains positive growth totaling10 and base
  growth × (L + 4). The stored starting vector does not replace that historical
  formula.
- Version 2 requires starting total100 and positive growth totaling18; base is
  starting + (L − 1) × growth.
- Version 3 requires starting total100, positive growth totaling20 and
  starting = 5 × growth per attribute, so deterministic base is growth × (L + 4).
  Since 0.95.0-beta.1 the installed extraGrowth list is empty, so no Skill adds
  a bonus roll in a new game. Games started earlier keep the Skill/rank chance
  rows and the specialty scaling they captured, independent of the fixed vector;
  rows always come from captured rules, not newly installed defaults.
- Version 4 requires starting total 6 and growth percentages totaling 100. Each
  level gives one point, rolled by those percentages, so there is no deterministic
  base formula. The roll comes from the match, the hero and the level
  (`lib/callback/HeroLevelDraws.h`), so loading a save and doing other things first
  gives the same point. A hero created above level 1 gets the points of the levels
  below by the same rolls, from every map format, in prisons and in the tavern; so does
  a campaign hero whose attributes do not travel to the next scenario. The installed classes use this version. Heroes with a level-step
  specialty add its `primaryPerStep` vector once every `levelStep` levels.
- Unsupported versions and malformed/nonintegral ratings are rejected.
  Calculations use 64-bit intermediates and the existing primary cap when ratings
  are installed. Neither a new mutable counter nor per-update polling is needed.

The discriminator belongs inside the JSON profile already captured for each hero.
Do not add current progression or extra-roll policies to historical absent rules
during reload, campaign crossover or fixture setup. Preserve the serialized
randomizer and authoritative level-up order; a selected perk must not retroactively
change a roll taken from the pre-offer view. Every gained level rolls its
attributes at once, before any of the waiting choices. In a game started before
0.95.0-beta.1, which still rolls for Skills, a Skill rank chosen for an earlier
level therefore counts from the next level gained.

A specialty that raises an attribute adds points every so many levels
(`PrimaryByLevel`). They follow from the hero's level and are never stored.

Class IDs and displayed names are different concerns: Tower core:alchemist is
Battle Mage, Stronghold core:battlemage is Shaman, Conflux core:planeswalker
is Avatar and Rampart core:ranger is Warden; Solmyr is a Wizard.
Prototype class changes do not prove that historical class identity was captured.

## The scale of a point

A class starts with six points and gains one a level, so attributes are small
numbers. Most combat formulas in C++ are written for a rating: a New Horizons hero has
`RATING_PER_POINT` (20) of it for each point. `heroAttributes::rating` is the only place that
multiplies. The amounts in JSON are written per point. Orders and Faith count
points directly. A hero of the original rules is not multiplied, and neither is the
spell power of a creature. A creature's unit of power counts for half a hero's
point in the coefficients of direct damage. `CI/check_hero_attribute_reads.py`
finds code that reads an attribute without the scale.

A point of Knowledge gives 10 maximum Mana and recovers 1 Mana a day. Without
Knowledge a hero holds no Mana. Without Spell Power only the fixed part of a spell
works, and a timed spell lasts one round.

## Source and regression ownership

The shared implementation is in lib/entities/hero/NewHorizonsPrimaryProfile.cpp,
NewHorizonsPrimaryGrowth.cpp and NewHorizonsHeroRules.cpp. Protect:

- NewHorizonsHeroRulesTest.ResolvedSnapshotDoesNotFollowChangedInstalledProfile
  and ExplicitProgressionVersionKeepsOldAndNewSnapshotsIndependent.
- NewHorizonsPrimaryGrowthTest's independent-roll boundaries and ignored legacy
  chance rows.
- Server NewHorizonsHeroGrowthTest.cpp's real initialization, authored map XP,
  Knowledge-derived mana, authoritative level-ups, randomizer serialization,
  mixed-profile world reload and campaign crossover.
- Installed-class fixtures without hero-rule overrides, including actual
  Intelligence and legal captured development rather than an assumed empty perk
  state. Pair historical hero rules with matching legacy perk/development policy.

These are regression requirements and source entry points, not a new execution
receipt. Historical version-2 native evidence cannot certify a version-3 build,
ordinary rendered starts, campaigns, Windows or a playable-snapshot promotion.

## Default adventure-map Primary Attribute rewards

`config/newHorizonsPrimaryRewards.json` owns the build-time legacy-point value
for the listed default map trainers, Scholar primary fallback and Fortress Cage
of Warlords. The curated module generator resolves their amounts and text into
registered object/building overlays. These concrete rewards are captured when
objects and towns initialize; existing saves retain their captured amounts and
visit history, including unvisited objects and unbuilt town trainers. This does
not migrate authored map rewards or hero attributes. Artifact equipment and
other authored town effects retain their separate content definitions.
