# Bonus System

## Precise general outgoing damage premium

`GENERAL_DAMAGE_PREMY_PERMILLE` adds a common outgoing creature damage premium
in permille. A value of55 contributes5.5%. It adds to
`GENERAL_DAMAGE_PREMY` at the same stage before damage-specific multipliers,
mitigation and the final damage cap. Forecasts and accepted damage read the same
captured value. Its ordinary `ONE_BATTLE` duration supports a saved advantage
that lasts through the next combat. Writers before the Stronghold specialty
format reject this bonus type.

## Resistance

`RESISTANCE` grants one of the three Resistances. Its subtype is
`resistanceMelee`, `resistanceRanged` or `resistanceMagic` and its value is in
basis points, so `2500` is 25 percentage points. Sources add up; only the
result is capped at 50%, and each bonus keeps its own value so that removing
one resolves again from the rest. `RESISTANCE_PENETRATION` uses the same
subtypes and units: it is carried by whoever deals the damage and is
subtracted from the target's capped Resistance, up to the cap the game's
captured rules define.

Only a plain additive value counts: the value type must be `ADDITIVE_VALUE`
(the default) and the bonus must have no effect range. The JSON loader reports
any other Resistance bonus to the mod author and drops it; one built in code is
ignored. A negative total is no Resistance.

`lib/battle/resistance/ResistanceCollect.h` and `ResistanceValue.h` are the only
readers of both types. The first returns the list of sources with their labels
and the resolved breakdown for explanations; the second returns the same sums as
plain numbers for a hit, without building a list or translating a label. A
source is labelled by the title of its description (`{Name}`), else by the
artifact, spell, creature, Skill or hero it comes from, and has an empty label
when none of them can be named. The creature-ability
suppression list does not name `RESISTANCE`, so a creature cannot forget a
Resistance that comes from its nature. Writers before format 1206 reject both
types.

A battle consults Resistance only when its captured magic rules are ruleset 3
and carry a `resistance` block (`rulesetVersion` 1 and
`penetrationCapBasisPoints`); the block is refused in an older ruleset. The
installed rules define it, so every new game plays by it, and no save from
before it loads (format 1209 is the minimum). Rules without the block still
reach the older multiplicative physical protection and its cap; only tests build
them. With the block,
`lib/battle/resistance/ResistanceAttack.h` resolves the Melee or Ranged
Resistance of an ordinary physical attack once per damage calculation. The kind
is the one the attack was given (`battle::damageKind`), carried on the payload.
The sources are the defender's `RESISTANCE` bonuses, then those that belong to
the attack, the 50% cap, then penetration (the attacker's
`RESISTANCE_PENETRATION` bonuses and what only this attack pierces with, under
the captured cap). A bonus list is requested only when the unit's presence bits
allow the type. The calculator removes that share from the whole damage number
in integers, before the minimum of one and `DAMAGE_RECEIVED_CAP`.

The sources of the attack come from two places:

- `ResistanceSources.h` is the table of what Skills, perks, Orders,
  specialties, the Defend stance and the battlefield give: one row per source
  with its name, the kinds it protects against and its final value. The payload
  still carries each number the way the older rules computed it;
  `ResistanceAttackPreparation.cpp` records which Order or specialty stands
  behind a total. Every source tied to the Defend stance asks
  `resistance::countsAsDefending`.
- `ResistanceBonusBridge.h` reads the two older bonus types,
  `GENERAL_DAMAGE_REDUCTION` and `PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS`, as
  Resistance sources with their final values. It exists because a game without
  the block must keep reading the same data; when the block is installed each
  producer grants `RESISTANCE` itself and the bridge is removed.

Under the block the older protection stage is not read, and the protections
that were multipliers of their own (Bastion, ranged cover, Crisis
Command, a Phantom's physical factor, petrification) are sources inside the
cap, as is Hardened. What makes a target take more damage stays a separate
multiplier. A retaliation weakened by Feint, Evasive Flight, Startle or
Dauntless Assault is one modifier of the attacker's output (strongest only, at
most 50%), not a Resistance. No other protection multiplies on top of
Resistance, so protections alone leave an ordinary attack at least half of its
damage and a retaliation at least a quarter. Four things still lower a blow
further and are not protections of that kind: Defense in the Attack against
Defense layer, the attacker's own penalties (range, walls, an unlucky strike,
Forgetfulness, a reduced Attack), the halved damage of a Magic or Psychic
Elemental against a target immune to it, and absorb pools with the cap on
damage received. A physical payload that did not pass the
ordinary preparation is refused instead of falling back to the older
protection. Magical damage is unchanged by the block.

Under the block some values also change form. A specialty that grows with the
hero (Shield and Sword, Demonic Solidarity, Stone Sentinel) is a base value
plus one point per two levels, rounded down, under its ceiling. A Defend
doubled by Battlefield Mastery gives Defense in place of the doubling, the
Earth tide gives Defense
beside its Resistance, each Living Armor has double Health (their number and
damage do not change) and a Phantom double Integrity in place of the older
reduction. A Paradox Shield cast marks its physical bonus with a stacking key,
and a marked stack ignores Melee and Ranged penetration; against spell damage
the perk keeps its older points until spells meet Magic Resistance. A physical
attack that names the Magic kind meets no Melee or Ranged Resistance and is
protected the older way, Hardened and Startle included.

`CI/check_resistance_sources.py` enumerates the protection fields of the
payload, the slots of the factor array, the final factors, the code and data
that grant the older bonus types (with counts), the bridge's stacking keys and
producers that would grant `RESISTANCE` beside an older bonus, and compares
them with `CI/resistance_sources.json`. A new protection must be added to the
table or recorded there with a reason. Its docstring lists what a text check
cannot see, chiefly a product folded into an existing factor. Entries marked
`notYet` list what is still missing; the block must not be installed while any
remain.

## Random creature enchantment targeting

`RANDOM_SPELLCASTER.val` remains the creature's spell proficiency. Absent
`addInfo` (or `addInfo: 0`) preserves the allied beneficial pool. The opt-in
`addInfo: 1` also permits hostile targets through a fixed temporary,
single-creature debuff pool: Curse, Weakness, Slow, Misfortune, Sorrow and
Forgetfulness. The actual proficiency and battlefield proficiency raise apply
to target legality; mass forms, unavailable spells, immunities and current
target restrictions are filtered before drawing. Recipient selection does not
select the outcome. The server draws once from the legal pool using its RNG;
client legality and AI expected-value predictions inspect that same pool
without drawing. Both polarities use the existing `CASTS` allowance.
The opt-in accepts only an explicitly stored scalar integer0 or1. Present
nulls, fractional numbers, arrays, booleans and unknown values are rejected
by the parser; runtime metadata with a different scalar type fails closed.

## Elemental final spell damage

`ELEMENTAL_SPELL_DAMAGE` grants a percentage bonus to final magical damage for
an explicitly tagged spell element. Subtypes `spellElementAir`, `spellElementFire`,
`spellElementWater`, and `spellElementEarth` are independent of Magic Schools.
The New Horizons Orbs use value 25. A row of a hero without a subtype counts for
every damaging spell of that hero, also for spells without an element, and adds to
the row of the element. Otherwise untagged spells do not qualify, and physical
damage never does; no School affinity supplies a fallback element. Equipment removal uses
ordinary bonus-tree cache invalidation, without a scan or new usage state.

`ELEMENTAL_SPELL_DAMAGE_RECEIVED` is the separate recipient-side modifier, using
the same explicit element subtypes. Matching signed percentage-point values add:
`-50` halves incoming Fire damage and `25` increases incoming Water damage to
125%. The summed multiplier has a zero lower bound and saturating wide arithmetic.
It applies once after ordinary magical defenses and outgoing damage bonuses,
but before the per-creature damage cap. Untagged, nonmagical and nondamage spells
(including healing) are unchanged. No Magic School supplies an implicit element.

## Incoming magical vulnerability

`MORE_DAMAGE_FROM_SPELL` with an omitted subtype is the explicit all-magical
incoming increase. Its values add, with a zero lower bound on the summed
percentage. A value of 100 doubles otherwise mitigated magical damage. This
applies once to direct spells, magical abilities and magical creature attacks;
physical damage is excluded. The creature-attack stage reapplies the ordinary
damage cap and updates the casualty estimate after amplification.

An explicit spell-ID subtype retains its historical signed formula and earlier
ordering. It is not included in the all-magical sum. The omitted-subtype modifier
does not introduce a general negative magical-resistance mechanism. Use
`PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS` for physical-only intrinsic resistance;
legacy `GENERAL_DAMAGE_REDUCTION` selectors are not interchangeable with it.

## Casualty-based creature damage

`CASUALTY_DAMAGE_PERCENTAGE` applies to the existing eligible ordinary melee
attack. Subtype 0 reads the attacker's native casualty percentage, while subtype 1
reads a living target's native casualty percentage. Their values remain whole
percentage caps. Subtype 2 reads the same living-target ratio with a permille
cap, preserving fractional caps such as Vokial's 52.5% as 525. It does not change
how native casualties are counted. Historical subtype 0/1 bonuses retain their
integer damage-composition order. The final transient native damage payload
accepts fractional percentages, and each attack applies its casualty bonus once.

## Canonical builtin identifiers

Builtin bonus identifiers come from `BONUS_LIST` and are initialized before
optional presentation metadata. A missing icon or description must not erase a
bonus type’s identity. Bonus and dependency-limiter JSON retain distinct canonical
names even when their other fields are identical.

Display descriptions use `${val}` for the raw value or `${val.basisPoints}`
for an exact percentage, including its percent sign: `7500` becomes `75%`,
and `1250` becomes `12.5%`. `${val.signedBasisPoints}` writes the sign as well
(`+25%`, `-5%`). Display metadata does not change damage rules.

`LONG_REACH` descriptions use `${reach}` for the effective maximum occupied-hex
distance, read through `battleReach::maximumMeleeDistance` from the complete bonus
bearer. `${val}` remains the raw bonus and must not label the maximum distance.
The melee lance cursor displays this same maximum as a small counter, independent
of the hovered target's distance. A Reach attack still requires a clear straight
corridor and retains ordinary melee damage and retaliation classification.

Binary bonus types continue to serialize their existing enum values. The typed
`NONE` encoder sentinel and invalid-index rejection are unchanged.

### Command army projection serialization

Bonuses recognized by `commandArmyBonuses::isProjectedBonus` require format1158,
`NEW_HORIZONS_COMMAND_AUTHORITY`. Direct Bonus and enclosing Bonus/parameter,
list and node preflights reject downlevel output before their payload prefixes,
including projections nested in combat-event parameters. Readers also reject
these records under earlier formats.

`OwnedBonusCaptureCodec` uses an explicit1158 local clone profile for current
sources, separately from transport/save admission. Historical1151,1153 and1155
profiles remain recognized;1156 shares1155, and native1157 uses its own profile.
An exact known capability mask and source epoch must agree. Unknown epochs and
partial masks are rejected; selecting a clone representation never activates a
hero policy or permits loading an older world.

## Explicit status tags

`Bonus::statusTags` records opt-in status classification. `DEBUFF` means the
author classified this applied status as a debuff; a negative value or low
Morale alone is not a tag. `statusIdentity` optionally distinguishes statuses
sharing a source/SID. Leave it empty for the ordinary existing identity.
Components of the same logical status should use the same identity. Generic
duration refresh preserves original numerical payload and caster provenance,
retains explicit classification and must not merge distinct explicit identities.
Consecrated Arms prayer removal also matches the explicit identity and stacking
group, so removing one prayer preserves other prayers with identical numerical
payloads.
Tags travel with copied bonuses and their ordinary removal lifecycle. This is
metadata infrastructure, not an active effect counter or automatic tagging of
existing content. New Horizons Pandemonium's unresolved count/perk semantics
remain in the user-priority queue.

The bonus system of VCMI is a set of mechanisms that make handling of different bonuses for heroes, towns, players and units easier. The system consists of a set of nodes representing objects that can be a source or a subject of a bonus and two directed acyclic graphs (DAGs) representing inheritance and propagation of bonuses. Core of bonus system is defined in HeroBonus.h file.

## Bonus System Nodes

![Bonus System Nodes Diagram](../images/Bonus_System_Nodes.svg)

Legend:

- brown: actual nodes, and members of bonus system graph
- cyan: constant nodes that act only as source, and can not receive bonuses
- gray: virtual nodes to clarify graph layout. Actual node is located below. For example, there is no entity for "Visiting Hero", instead visiting hero is hero that is attached to player node only via Town node.

## Propagation and inheritance

Each bonus originates from some node in the bonus system, and may have propagator and limiter objects attached to it. Bonuses are shared around as follows:

1. Bonuses with propagator are propagated to "matching" descendants in the red DAG - which descendants match is determined by the propagator. Bonuses without a propagator will not be propagated.
2. Bonuses without limiters are inherited by all descendants in the black DAG. If limiters are present, they can restrict inheritance to certain nodes.

Inheritance is the default means of sharing bonuses. A typical example is an artefact granting a bonus to attack/defense stat, which is inherited by the hero wearing it, and then by creatures in the hero's army.
A hero's Attack and Defense reach its creatures this way, point for point, in the original rules and in New Horizons: the creature window, the battle and the AI read the same inherited bonuses. A rule that adds Attack or Defense to a hero outside the bonus graph must export the same points for its creatures (`primaryByLevelArmyBonuses`), and an effect meant for the hero's own rules only needs a limiter.
A common limiter is by creature - e.g. the hero Eric has a specialty that grants bonuses to attack, defense and speed, but only to griffins.
Propagation is used when bonuses need to be shared in a different direction than the black DAG for inheritance. E.g. Magi and Archmagi on the battlefield reduce the cost of spells for the controlling hero.

### Technical Details

Bonus queries return shared owners of their result containers. Retain that owner
while iterating, particularly for uncached and unstacked queries. In C++20, a
range such as `*unit.getUnstackedBonuses(selector)` can outlive its temporary
`shared_ptr` and access a freed list. Store the query result in a local variable,
then iterate through it. Do not assume that a live unit or a cached parent owns
the returned container. The authoritative Force Lance casting regression covers
this lifetime in spell packet recording.

- Propagation is done by copying bonuses to the target nodes. This happens when bonuses are added.
- Inheritance is done on-the-fly when needed, by traversing the black DAG. Results are cached to improve performance.
- Whenever a node changes (e.g. bonus added), a global counter gets increased which is used to check whether cached results are still current.

Live stack initialization must invalidate count-dependent bonuses after health
and initialization receipts are complete. Reading maximum HP during health
initialization can cache the full bonus list against a partially initialized
creature count. `CStack::localInit` publishes the completed state; detached
projections must not invalidate the live graph. The ordinary-roster cases in
`NewHorizonsPassiveSpecialtyTest.cpp` protect this boundary.

Detached units evaluate count-sensitive bonuses against their own creature
count without invalidating the live graph. Changed-count results retain the
canonical limiter, stacking and selector order and are cached per exact source
and state key. Count, source-version and assignment changes invalidate local
scalar queries as well as the complete-list cache. Unchanged-count units retain
the native cached query path.

Re-exporting a nonpropagated bonus already accepted by the same node is
idempotent by pointer identity. This matters when an in-process battle is
initialized after setup has already exported its bonuses. Decoded nodes still
need their first export. Distinct bonus objects with equal values remain
independent; one ordinary removal must clear the removed object's local effect
and invalidate descendant queries. This rule does not change propagation.

## Operations on the graph

There are two basic types of operations that can be performed on the graph:

### Adding a new node

When node is attached to a new black parent (the only possibility - adding parent is the same as adding a child to it), the propagation system is triggered and works as follows:

- For the attached node and its all red ancestors
- For every bonus
- Call propagator giving the new descendant - then attach appropriately bonuses to the red descendant of attached node (or the node itself).

E.g. when a hero equips an artifact, the hero gets attached to the artifact to inherit its bonuses.

### Deleting an existing node

Analogically to the adding a new node, just remove propagated bonuses instead of adding them. Then update the hierarchy.

E.g. when a hero removes an artifact, the hero (which became a child of the artifact when equipping it) is removed from it.

Note that only *propagated* bonuses need to be handled when nodes are added or removed. *Inheritance* is done on-the-fly and thus automatic.

## Limiters

`getUnstackedBonuses(selector)` exposes limiter-applied, updater-processed
effects before same-key stacking selection. Consumers that transform individual
effects must transform copies, then call `stackBonuses()` and `totalValue()`;
never mutate shared cached bonuses. The ordinary `getAllBonuses` query retains
its existing stacking semantics. Both views share the existing tree-version
cache invalidation, rather than introducing a periodic graph scan.

`Bonus::appliedByEnemy` records target-relative hostility at effect application.
It is not the dynamically computed `bonusOwner` used by propagated auras.
Duration-only refresh preserves the original effect value and provenance;
restoration preserves copied provenance, and later control changes do not
rewrite it. Missing legacy provenance defaults to false (unclassified), not a
guess based on negative values or the spell's polarity.

`Bonus::spellCasterOwner` separately records the stable owner of the effective
side that applied a spell effect. It is not inferred from `appliedByEnemy` or
the dynamic `bonusOwner`. When a spell effect is transferred to another target,
its origin remains unchanged and target-relative hostility can be recalculated
for the new recipient. Unknown legacy provenance remains
`PlayerColor::CANNOT_DETERMINE`. Ordinary duration-only refreshes retain the
stored owner; an effect-specific refresh that replaces its marker records the
new application owner.

If multiple limiters are specified for a bonus, a child inherits the bonus only if all limiters say that it should.

So e.g. a list of multiple creature type limiters (with different creatures) would ensure that no creature inherits the bonus. In such a case, the solution is to use one bonus per creature.

## Speed and Initiative

`STACKS_SPEED` is movement and `STACKS_INITIATIVE*` is turn order. The creature
loader gives every creature one `STACKS_INITIATIVE_BASE`: its `initiative` field,
or a copy of its `speed` field. No code derives one statistic from the other.
An effect that should change both needs a bonus for each.

## Propagators

## Updaters

Updaters are objects attached to bonuses. They can modify a bonus (typically by changing *val*) during inheritance, including bonuses that a node "inherits" from itself, based on properties (typically level) of the node it passes through. Which nodes update a bonus depends on the type of updater. E.g. updaters that perform updates based on hero level will update bonuses as the are inherited by heroes.

The following example shows an artifact providing a bonus based on the level of the hero that wears it:

```json
   "core:greaterGnollsFlail":
   {
       "text" : { "description" : "This mighty flail increases the attack of all gnolls under the hero's command by twice the hero's level." },
       "bonuses" : [
           {
               "limiters" : [
                   {
                       "parameters" : [ "gnoll", true ],
                       "type" : "CREATURE_TYPE_LIMITER"
                   }
               ],
               "subtype" : "primSkill.attack",
               "type" : "PRIMARY_SKILL",
               "val" : 2,
               "updater" : "TIMES_HERO_LEVEL"
           }
       ]
   }
```

## Fractional magical damage reduction

Non-spell magical abilities use `newHorizonsMagicalAbilityDamage::adjustDamage`.
For saved New Horizons multiplicative-MDR battles it combines independent
ANY-school percent/basis-point sources, Hold the Line and controller-derived
perk protection with the ordinary magical reduction cap. This is damage
mitigation, not a spell cast: it does not invoke Magic Resistance, School or
spell-specific immunity, Spell Lock, caster bonuses or elemental Orb bonuses.
Outside that saved profile it leaves the ability's raw damage unchanged; it
does not alter any existing legacy spell path.

`SPELL_DAMAGE_REDUCTION_BASIS_POINTS` stores an independent reduction source
in basis points: 100 equals 1%, and values are bounded to 0–10000 at damage
resolution. Its subtype follows `SPELL_DAMAGE_REDUCTION` (a Spell School or
`any`). New Horizons magic-rules v3 combines these sources multiplicatively
with percent-based reduction sources; it does not sum their percentages.
Timed spell applications use ordinary `SPELL_EFFECT` source IDs and `N_TURNS`
lifetimes, so refresh and Dispel use the existing spell-bonus lifecycle.
Legacy rule snapshots retain their original damage-reduction behavior.

## Fractional physical damage reduction

`PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS` stores an independent physical
reduction source: 100 equals 1%. The captured New Horizons physical mitigation
stage groups bonuses by source type and source ID, retains each group's bonus
value-type rules, and multiplies distinct sources with the other explicit
physical reductions. The captured global physical cap applies after stacking;
this bonus does not bypass it. Creature Defense is a separate earlier layer.
It affects melee and ranged physical damage, not magical damage or spell
targeting. Legacy profiles without that mitigation stage do not consume it.

Timed spells use ordinary `SPELL_EFFECT` source IDs and `N_TURNS` lifetimes;
recast/Dispel therefore use the existing effect lifecycle. The append-only type
requires `NEW_HORIZONS_SHIELD_OF_CHAOS_PHYSICAL_REDUCTION` serialization support;
down-saving its state to an older format is rejected.

## Hypnotize cast-time ceiling metadata

The `HYPNOTIZED` marker may carry a named `addInfo.maximumTargetHealth`
integer. The authoritative spell-effect recorder captures the exact
target-adjusted ceiling used by the original Hypnotize cast. This metadata does
not change control or targeting; it lets later effect-transfer rules evaluate
the original cast limit without re-running caster bonuses. A duration-only
refresh preserves the existing marker payload, matching normal `toUpdate`
semantics. Markers without the payload remain valid for older states. The
structured payload is stored in `BonusParameters` as a `JsonNode` and is
validated as a non-negative integer when parsed.

## Favorable creature probability modifiers

`FAVORABLE_CREATURE_CHANCE_MULTIPLIER_BASIS_POINTS` multiplies explicitly
classified favorable random creature procs. 10000 means unchanged probability;
use `INDEPENDENT_MIN` for a timed penalty. The shared
`favorableCreatureAbilityChanceBasisPoints(basePercentage)` getter returns
basis points, preserving fractional percentages. Zero chances stay zero and
deterministic abilities (base chance at least 100%) stay deterministic.
This is not a global RNG modifier: hero-owned machine bonuses, harmful Fear
rolls and random selection among deterministic outcomes are not consumers.

Authoritative percentage-biased rolls use `rollFavorableCreatureAbility`.
Fractional percentages are stochastically rounded before the existing roll;
the persistent bias stream retains its percentage-sized dice and unchanged
chances retain their original RNG path. Binomial mechanics such as Death Stare
instead consume the exact basis-point probability directly.

`MAXIMUM_LUCK` caps final attack Luck, including positive Luck transformations.
A zero cap prevents positive Luck without removing negative Luck. It also
prevents the Perfect Moment forced-positive-Luck action. Timed spell markers
use the existing spell-effect expiry and Dispel lifecycle. Both bonus types
require serialization feature `NEW_HORIZONS_CREATURE_PROBABILITY_MODIFIERS`;
down-saving either to an older format is rejected rather than losing state.

## Filtered adjacent units

`UNIT_ADJACENT` retains its historical exact `creature` match by default.
Optional `includeUpgrades`, `relationship` (`any`, `sameArmy`, `opposingArmy`),
`nativeTrait` (`any`, `undead`, `living`) and `anyCreature` narrow the neighbor
query. `anyCreature: true` replaces `creature`; supplying both is rejected.
Filtered queries exclude the subject itself and dead or ghost neighbors.
Native traits come from the neighbor's current creature form, without recursive
stack bonus queries. Army affiliation uses original/native ownership: Hypnotize
and Puppet Master do not transfer these passive auras. Projected positions use
the explicit projected roster and never fall back to live units.

Extended static filter metadata requires
`NEW_HORIZONS_ADJACENCY_FILTERS` (format1145). Loads through first-six format1144 reset the optional
fields and retain the original creature-only layout. Standalone and composite
limiter writers and enclosing Bonus writers reject unsupported filters before
their respective payload prefixes. Default filters retain the old wire layout
for earlier formats. This adds configuration metadata, not per-stack counters.

Captured ordinary-creature policies containing later optional specialty keys
also require format1145. Format1144's first-six reader rejects unknown keys,
including attack-only rows and explicit zero coefficients. First-six-only
captures remain valid1144 data; missing extension keys are never filled on load.

## Target-side magical reduction penetration

`TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION` is a target-side relative
penetration percentage (integer0..100), distinct from incoming magical damage
vulnerability. Its positive contributors join the existing independent
penetration product after aggregate magical reduction's95% cap. For example,
50% MDR with20% target penetration becomes40% MDR; zero MDR remainszero.
The bonus does not affect physical damage or bypass spell immunity. The
existing `stacking` field controls same-source nonstacking.

This appended bonus requires the pending format1145 capability
`NEW_HORIZONS_ADJACENCY_FILTERS`. Direct Bonus and enclosing SetStackEffect
writers reject an unsupported target penetration before their payload prefixes.
No fields or bytes are added to earlier default Bonus or effect-packet layouts.
Current spell and raw magical ability consumers use the shared MDR owner;
legacy spell captures retain their original source order and intermediate
floors, then restore the target modifier's relative share of their actual
positive reduction before damage-increasing effects. With no target modifier,
the prior arithmetic and rounding remain unchanged.

Ordinary physical strike riders use existing temporary Bonus state and
`UNTIL_NEXT_CREATURE_ACTIVATION` expiry. Initiative affects the queue before the selected
recipient's activation clears its penalty; this grants no extra activation.
Hero-spell continuations retain the effect; genuine Second Wind activations
expire it. Other existing bonus durations retain their prior behavior.
Their `HERO_SPECIAL`, `DEBUFF` and `NON_TRANSFERABLE` metadata distinguishes
them from spell effects and typed physical-affliction groups. Existing Cure
and Dispel do not remove these statuses. Supplied descriptions identify the
penalty and its next-activation lifetime; artwork is not required by the rule.
