# Bonus Types

The bonuses were grouped according to their original purpose. The bonus system allows them to propagate freely between the nodes, however they may not be recognized properly beyond the scope of original use.

## General-purpose bonuses

### NONE

Bonus placeholder that gives no effect

### MORALE

Changes morale of affected units

- val: change in morale, eg. 1, -2

### LUCK

Changes luck of affected units

- val: change in luck

### MAGIC_SCHOOL_SKILL

Changes mastery level of spells of affected heroes and units. Examples are magic plains terrain and magic school secondary skills

- subtype: school of magic
- val: level

### ON_COMBAT_EVENT

DEPRECATED. Use [COMBAT_EVENT_TRIGGER](#combat_event_trigger) instead, which reacts to the same events through a [combat script](../Lua/Combat_Event_Scripts.md) and is not limited to the two predefined actions below. Existing content declaring this bonus keeps working.

Allows to execute an action when specific event happens with affected unit

Subtypes:

- combatEventBeforeAttack: executed before unit attack another unit
- combatEventAfterAttack: executed after unit attack another unit
- combatEventBeforeAttacked: executed before unit is attacked by another unit
- combatEventAfterAttacked: executed after unit is attacked by another unit
- combatEventWait: executed when unit waits
- combatEventDefend: executed when unit defends
- combatEventBeforeMove: executed before unit starts movement
- combatEventAfterMove: executed after unit ends movement
- combatEventCast: executed after unit casts a spell

Bonus action:

- `targetEnemy`: if set to true, bonus will be added to opponent unit, if exists
- `bonus`: bonus to give. See bonus format. WARNING: make sure to correctly set bonus duration of such bonus

Spell action:

- `targetEnemy`: if set to true, spell will be casts on opponent unit, if exists
- `spell`: identifier of spell to cast
- `mastery`: mastery level with which to cast the spell

Example:

```json
{
	"type" : "ON_COMBAT_EVENT",
	"subtype" : "combatEventDefend",
	"addInfo" : {
		"effect" : [
			{
				"action" : "bonus"
				"targetEnemy" : false,
				"bonus" : {
					"type" : "STACKS_SPEED",
					"val" : -1,
					"duration" : "N_TURNS",
					"turns" : 1
				}				
			},
			{
				"action" : "spell",
				"spell" : "bless",
				"mastery" : 0,
				"targetEnemy" : false
			}
		]
	}
}
```

### COMBAT_EVENT_TRIGGER

Runs a [combat script](../Lua/Combat_Event_Scripts.md) when an event happens with affected unit.

Unlike the deprecated [ON_COMBAT_EVENT](#on_combat_event) the subtype does not select an event - the script is called on every combat event it implements a handler for, including the start of the battle and of each round, which that bonus can not react to at all.

- subtype: combat script to run
- val: magnitude of the ability, whatever that means for this script
- addInfo: optional, arbitrary json used to initialize the script on every call, the same way spell effect parameters initialize a spell effect script. Read-only - a script that needs to remember something between events must store it itself, for example in a bonus of its own.

Several scripts may react to the same event on the same unit. The order they run in is the `priority` declared by each script, not the order the bonuses appear in.

Example:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "spikes",
	"val" : 10,
	"addInfo" : {
		"poison" : true
	}
}
```

## Player bonuses

Intended to be setup as global effect, AI cheat etc.

### RESOURCES_CONSTANT_BOOST

Bonus that does not account for propagation and gives specific amount of extra resources per day

- subtype: resource identifier
- val: - resource amount

### RESOURCES_TOWN_MULTIPLYING_BOOST

Bonus that does not account for propagation and gives extra resources per day with amount multiplied by number of owned towns

- subtype: resource identifier
- val: - base resource amount to be multiplied times number of owned towns

## Hero bonuses

### MOVEMENT

Increases amount of movement points available to affected hero on new turn

- subtype:
  - heroMovementLand: only land movement will be affected
  - heroMovementSea: only sea movement will be affected
- val: number of movement points (100 points for a tile)

### WATER_WALKING

Allows movement over water for affected heroes

- val: Penalty to movement, in percent (Basic Water Walk - 40, Advanced Water Walk - 20)

### FLYING_MOVEMENT

Allows flying movement for affected heroes

- val: Penalty to movement, in percent

### NO_TERRAIN_PENALTY

Eliminates terrain penalty on certain terrain types for affected heroes (Nomads ability).

Note: to eliminate all terrain penalties see [ROUGH_TERRAIN_DISCOUNT](#rough_terrain_discount) bonus

- subtype: type of terrain, eg `sand`

### TERRAIN_NATIVE

Affected units will view any terrain as native. This means army containing these creature will have no movement penalty, and will be able to see Mines and Quick Sand in battle.

### PRIMARY_SKILL

Changes selected primary skill for affected heroes and units

- subtype: primary skill
- addInfo: 1 - only for melee attacks, 2 - only for ranged attacks

### SIGHT_RADIUS

Reveal area of fog of war around affected heroes when hero is recruited or moves

- val: radius in tiles

### DARKNESS

On each turn, hides area in fog of war around affected objects for all players other than town owner. Areas within scouting range of owned objects are not affected

NOTE: when used by heroes, effect would still activate only on new turn, and not on every hero movement

- val: radius in tiles
- addInfo: optional, activation period (e.g. 7 = weekly, 28 = monthly)

### FULL_MAP_SCOUTING

On each turn, reveals entire map for owner of the bonus

- addInfo: optional, activation period (e.g. 7 = weekly, 28 = monthly)

### FULL_MAP_DARKNESS

On each turn, hides entire map in fog of war for all players other than town owner. Areas within scouting range of owned objects are not affected

- addInfo: optional, activation period (e.g. 7 = weekly, 28 = monthly)

### MANA_REGENERATION

Restores specific amount of mana points for affected heroes on new turn

- val: amount of spell points to restore

### MANA_PERCENTAGE_REGENERATION

Restores specific percentage of mana pool for affected heroes on new turn. If hero has both MANA_REGENERATION and MANA_PERCENTAGE_REGENERATION, only bonus that gives more mana points will be active

- val: percentage of spell points to restore

### SKELETON_TRANSFORMER_TARGET

Unit affected by this bonus will be transformed into creature other than Skeleton when placed into Skeleton Transformer

- subtype: type of creature to which this unit should be converted

### ALIGNMENT_MIX

Allows mixing of creatures of different factions in affected armies without penalty to morale. All mixable alignments count as a single one, so such army also receives the morale bonus for troops of one alignment

- subtype: alignment that can be mixed - `alignmentGood`, `alignmentEvil`, `alignmentNeutral` or `alignmentNone`. Factions that declare `none` as their alignment, such as neutral creatures, belong to `alignmentNone`

Use one bonus per alignment that should be mixable. Angelic Alliance uses `alignmentGood` and `alignmentNeutral`, Temple of Loyalty uses all four.

Replaces `NONEVIL_ALIGNMENT_MIX`, which is deprecated but still supported and acts as `alignmentGood` plus `alignmentNeutral`.

### SURRENDER_DISCOUNT

Changes surrender cost for affected heroes

- val: decrease in cost, in percentage

### IMPROVED_NECROMANCY

Bonus allows the hero to raise specific creatures from corpses after battle.

If the hero has multiple bonuses of the same type, the game will select the unit with the higher level. If the units have the same level, the game will select the unit with the higher market value (the total cost of the unit in gold, including converted resources).

If the hero has no free space for the target creature but has space for its upgrade (including subsequent upgrades), the upgraded unit will be raised instead at a rate of two-thirds.

- subtype: creature raised
- val: Necromancer power
- addInfo: Requried total level of Necromancer power for this bonus to be active (val of all bonuses of this type)

Example (from Cloak Of The Undead King):

```json
{
    "type" : "IMPROVED_NECROMANCY",
    "subtype" : "creature.walkingDead",
    "addInfo" : 1, // requires 1 val of IMPROVED_NECROMANCY from other source, e.g. skill
    "val" : 0 // does not provides levels of necromancer power on its own
}
```

### LEARN_BATTLE_SPELL_CHANCE

Determines chance for affected heroes to learn spell cast by enemy hero after battle

- val: chance to learn spell, percentage

### LEARN_BATTLE_SPELL_LEVEL_LIMIT

Allows affected heroes to learn spell cast by enemy hero after battle

- val: maximal level of spell that can be learned

### LEARN_BATTLE_SPELL_CHANCE_PRE_BATTLE

Determines chance for affected heroes to learn spells from enemy hero spellbook at battle start (before first turn)

- val: chance to learn each spell, percentage

### LEARN_BATTLE_SPELL_LEVEL_LIMIT_PRE_BATTLE

Allows affected heroes to learn spells from enemy hero spellbook at battle start (before first turn)

- val: maximal level of spell that can be learned

### LEARN_MEETING_SPELL_LIMIT

Allows affected heroes to learn spells from each other during hero exchange

- val: maximal level of spell that can be learned

### ROUGH_TERRAIN_DISCOUNT

Reduces movement point penalty when moving on terrain with movement cost higher than base movement cost Cannot reduce movement cost lower than base movement cost. See the `movementCostBase` parameter in the game config and the `BASE_TILE_MOVEMENT_COST` bonus type. Used for the Pathfinding skill

- val: penalty reduction, in movement points per tile.

### BASE_TILE_MOVEMENT_COST

Change the minimum cost required to move from one tile to another while off-road by the specified value. Has no effect on road movement. Used for pathfinding in HotA

- val: positive value increases the minimum cost, negative value decreases it.

### WANDERING_CREATURES_JOIN_BONUS

Increases probability for wandering monsters to join army of affected heroes

- val: change in disposition factor when calculating join chance

### BEFORE_BATTLE_REPOSITION

Allows affected heroes to position army before start of battle (Tactics)

- val: distance within which hero can reposition his troops

### BEFORE_BATTLE_REPOSITION_BLOCK

Reduces distance in which enemy hero can reposition. Counters [BEFORE_BATTLE_REPOSITION](#before_battle_reposition) bonus

- val: distance within which hero can reposition his troops

### HERO_EXPERIENCE_GAIN_PERCENT

Increases experience gain from all sources by affected heroes

- val: additional experience bonus, percentage

### STACK_EXPERIENCE_GAIN_PERCENT

Increases experience gain from combat by affected units. No effect if stack experience is off. Has no effect on commanders

- val: additional experience bonus, percentage

### UNDEAD_RAISE_PERCENTAGE

Defines percentage of enemy troops that will be raised after battle into own army (Necromancy). Raised unit is determined by [IMPROVED_NECROMANCY](#improved_necromancy) bonus

- val: percentage of raised troops

### MANA_PER_KNOWLEDGE_PERCENTAGE

Defines percentage of mana points that hero gains per each point of knowledge (Intelligence)

- val: percentage of mana points per knowledge

### HERO_GRANTS_ATTACKS

Gives additional attacks to specific creatures in affected army (Artillery)

- subtype: creature to give additional attacks
- val: number of attacks

### BONUS_DAMAGE_CHANCE

Gives specific creature in affected army chance to deal additional damage (Artillery)

- subtype: creature to give additional damage chance
- val: chance to deal additional damage, percentage

### BONUS_DAMAGE_PERCENTAGE

Defines additional damage dealt for creatures affected by BONUS_DAMAGE_CHANCE bonus (Artillery)

- subtype: creature to give additional damage percentage
- val: bonus damage, percentage

### MAX_LEARNABLE_SPELL_LEVEL

Defines maximum level of spells than hero can learn from any source (Wisdom)

- val: maximal level to learn

### COMBAT_MANA_BONUS

Grants affected hero additional mana for the duration of combat. Bonus may give total mana above mana limit. Any additional mana not spent during combat will be lost.

- val: amount of additional mana

### SPELL_CAST_COUNTER

Internal bonus, do not use

## Hero specialties

### SPECIAL_SPELL_LEV

Gives additional bonus to effect of specific spell based on level of creature it is cast on. Applies to `damage`, `heal` and `demonSummon` effects. Uses multiply-first rounding (`floor(val * heroLevel / targetLevel)`) and is kept only for backward compatibility - prefer [SPECIAL_SPELL_SCALING](#special_spell_scaling), or the `spellScalingPercentage` hero specialty shortcut, for new content.

- subtype: identifier of affected spell
- val: bonus to spell effect, percentage; expected to be combined with the `TIMES_HERO_LEVEL` updater

### SPECIAL_SPELL_SCALING

Same purpose as [SPECIAL_SPELL_LEV](#special_spell_lev), but with H3-correct rounding (`val * floor(heroLevel / targetLevel)`) and no hero-level updater - the hero level scaling is applied internally. Applies to `damage` and `heal` effects, and to buff/debuff magnitudes placed by `timed` effects (Shield, Frenzy, Forgetfulness, ...). Usually configured through the `spellScalingPercentage` hero specialty shortcut.

- subtype: identifier of affected spell
- val: bonus to spell effect per step, percentage

### SPELL_DAMAGE

Gives additional bonus to effect of all spells of selected school

- subtype: affected spell school
- val: spell effect bonus, percentage

### SPECIFIC_SPELL_DAMAGE

For `damage`, `heal` and `demonSummon` spell effects, increases spell power by specific percentage

- subtype: identifier of affected spell
- val: bonus to spell effect, percentage

### SPECIAL_PECULIAR_ENCHANT

Gives creature under effect of this spell an additional bonus that depends on the creature tier.

- subtype: affected spell identifier, ie. `spell.haste`
- addInfo: per-level bonus values, as an array indexed by creature level; the last element is reused for levels beyond its length. If not set, defaults to `3/3/2/2/1/1/0` tier bracket (H3-style specialty).

### SPECIAL_ADD_VALUE_ENCHANT

Modifies 'val' parameter of spell effects that give bonuses by specified value. For example, Aenain makes Disrupting Ray decrease target's defense by additional 2 points:

```json
"disruptingRay" : {
    "addInfo" : -2,
    "subtype" : "spell.disruptingRay",
    "type" : "SPECIAL_ADD_VALUE_ENCHANT"
}
```

- subtype: affected spell identifier
- addInfo: value to modify 'val' parameter of targeted spell effects by

### SPECIAL_FIXED_VALUE_ENCHANT

Changes 'val' parameter of spell effects that give bonuses to a specified value. For example, Fortune cast by Melody always modifies luck by +3:

```json
"fortune" : {
    "addInfo" : 3,
    "subtype" : "spell.fortune",
    "type" : "SPECIAL_FIXED_VALUE_ENCHANT"
}
```

- subtype: affected spell identifier
- addInfo: value to set 'val' parameter of targeted spell effects to

### SPECIAL_UPGRADE

Allows creature being upgraded to another creature (Gelu, Dracon)

- subtype: identifier of creature that can being upgraded
- addInfo: identifier of creature to which perform an upgrade

## Artifact bonuses

### SCHOOL_SPELL_POWER

Adds Spell Power to the spells of affected hero that belong to a School

- subtype: spell school, or none for all spells
- val: additional Spell Power

### HERO_SPELL_POWER_PERCENTAGE

Changes the Spell Power with which affected hero casts spells, after all points

- val: change in percent

### SPELL_COST_PERCENTAGE

Changes the Mana cost of combat spells of affected hero. A changed cost rounds to the nearest whole Mana and is at least 1. A reduction always takes off at least 1 Mana from a spell that costs 3 or more

- subtype: spell school, or none for all spells
- val: change in percent. Negative values make spells cheaper

### ENEMY_SPELL_COST

Combat spells of the hero who fights against affected hero cost more Mana

- subtype: `spellLevelX`, the level of the spells
- val: additional Mana

### FIRST_REPEATED_SPELL_FREE

The first spell that affected hero casts for the second time in a battle costs no Mana

### FIRST_SPELL_DURATION

Prolongs the first helpful or harmful spell with a duration in rounds that affected hero casts in a battle

- val: additional duration, rounds

### SPELL_LEVEL_ONCE_PER_BATTLE

Affected hero can cast each spell of this level or higher only once in a battle

- val: the lowest level that the rule covers

### RESISTED_SPELL_DURATION

Changes how much Magic Resistance shortens the spells of affected hero that last a number of rounds

- val: change in percent. With -50 a Magic Resistance of 40% shortens a spell by 20%

### HERO_SPELL_DAMAGE_RECEIVED

Changes the damage that affected creature takes from the spells of heroes

- subtype: `spellLevelX`, the level of the spells
- val: change in percent

### LUCK_LOST_EACH_ROUND

Use with the `BATTLE_WIDE` propagator. All creatures in the battle lose Luck as rounds pass, from the first round on

- val: Luck lost with every round
- addInfo: the most Luck that can be lost

### GOLD_FROM_FALLEN_ENEMIES

After a victory affected hero receives a share of the Gold price of the enemy creatures that fell

- val: share in percent
- addInfo: the most Gold in one battle

### NEUTRAL_JOINING_THRESHOLD

Raises the share of the hero's army value up to which neutral creatures are willing to join, also for a hero without Diplomacy

- val: points added to the percentage

### PASSES_NEUTRAL_ARMY

- val: 1 for once a week, 2 for once a day

Once a week a neutral army that would fight affected hero lets the hero pass

### UNDEAD_ARMY

Marker that the game keeps on an army whose creatures are all Undead. Use it in limiters

### BATTLE_MOMENT

Marker that the game keeps on the creatures of a battle. Use it in a limiter to give an effect only while something is true, for example `{ "type" : "HAS_ANOTHER_BONUS_LIMITER", "bonusType" : "BATTLE_MOMENT", "bonusSubtype" : "momentFirstRound" }`

- subtype:
  - `momentFirstRound`: it is the first round
  - `momentAttackingTown`: the creature attacks a town
  - `momentAgainstNeutral`: the enemy army has no owner
  - `momentAgainstStronger`: the enemy army was stronger when the battle began

### ORDER_EFFICIENCY

Raises the share of Attack and Defense that every Order of affected hero uses

- val: points added to the efficiency in percent

### ELEMENT_SPELL_COST

Changes the price of the spells of an element. A spell costs at least 1 Mana

- subtype: `spellElementFire`, `spellElementWater`, `spellElementAir` or `spellElementEarth`
- val: change in Mana

### FIRST_SCHOOL_SPELL_FREE

The first spell of a School that affected hero casts in each battle costs nothing

- subtype: spell School

### WEEKDAY_SPELL_POWER

Each day of the week favours the spells of one School, in the order Light, Nature, Havoc, Sorcery, Chaos, Shadow. The seventh day favours all of them half as much

- val: Spell Power for these spells

### JOINING_PRICE

Changes the price that neutral creatures ask for joining affected hero

- val: change in percent

### QUICK_VICTORY_MOVEMENT

Affected hero receives Movement after a quick victory, once a day and not above the daily maximum

- val: Movement
- addInfo: the last round in which a victory counts as quick

### QUICK_VICTORY_USED

Marker that the game sets for the rest of the day when a hero has received that Movement

### SINGLE_SPELL_POWER

Affected hero casts one spell with more Spell Power

- subtype: spell
- val: Spell Power for this spell

### SHOOTING_RANGE

Adds hexes to the Range of affected shooter. Half of them, rounded up with the rest, also count for the distance without penalty. A shooter with unlimited Range gains nothing

- val: hexes

### WAIT_ATTACK_DAMAGE

Affected creature deals more damage with its first attack in a turn in which it has waited

- subtype: `damageTypeMelee` or `damageTypeRanged`
- val: additional damage in percent

### ENEMY_MORALE_REDUCTION

Affected creature loses less Morale to the spells and the items of the enemy

- val: share that does not count, in percent, rounded in favor of the creature

### AFFLICTION_DAMAGE_RECEIVED

Changes the damage that affected creature takes from Poison and Plague

- val: change in percent

### FIRST_FALLEN_RISES

Once in each battle, when a round begins, the first destroyed stack among the affected ones rises again. Its place must be free

- val: share of its creatures in percent

### SINGLE_SPELL_COST

Changes the Mana cost of one spell for affected hero

- subtype: spell
- val: change in percent, for example -15

### BUILDING_COST

Changes the Gold, Wood and Ore that a building costs in a town of the same player where affected hero stands. An item counts only if the hero wore it when the day began

- val: change in percent

### RECRUITMENT_COST

Changes the Gold that affected hero pays for creatures. An item counts only if the hero wore it when the day began

- val: change in percent

### POISON_DAMAGE

Poison that affected creature or hero causes deals more damage. Adds to Natural Venom and to other bonuses of the same kind

- val: additional damage in percent

### FIRST_MELEE_DAMAGE

Affected creature deals more damage with its first melee attack or retaliation in a battle

- val: additional damage in percent

### MELEE_BURN

Melee attacks of affected creature set the target on fire: it takes Fire damage at its next turn

- val: share of the damage dealt, in percent

### SPELL_ARC

A damage spell of affected hero also hits one enemy next to the target

- subtype: spell
- val: share of the full damage against that enemy, in percent

### SPELL_SECOND_TARGET

A damage spell that affected hero casts also hits the enemy nearest to the target. The second hit is not a cast: it sets
off nothing that a cast does. An immune enemy takes no damage, and no other is chosen

- subtype: spell
- val: share of the full damage against that enemy, in percent

### ROUND_CLEANSE

At the start of each round, removes harmful effects from the creatures of affected hero. The effect with the longest time left goes first

- val: number of effects

### OPENING_BLOOD_PRICE

When a battle begins, a share of the largest living stack of affected hero dies. At least one creature dies and at least one stays

- val: share in percent

### OPEN_PAGE_SPELL

Affected hero can cast one spell of the levels up to val. The spells follow each other in an order that is fixed for the whole game, one each week

- val: highest level of the spells

### FIRST_HOSTILE_SPELL

The first harmful spell of the enemy hero that reaches the side of affected creature in a battle deals less damage to it, and its effects last fewer rounds, at least 1

- val: reduction in percent

### SPELL_SLOW_REDUCTION

Harmful spells take less Speed from affected creature, and a spell that roots it lasts 1 round less, at least 1

- val: reduction in percent

### FIRE_WALL_PROTECTION

Affected creature crosses a Fire Wall unharmed and does not use it up

### SPELL_ECHO

When the next round begins, the first target of the spell takes a share of its damage again. Only the first such spell in a battle counts

- subtype: spell
- val: share in percent

### BLOODIED_ENEMY_MORALE

At the start of each round, enemy stacks that have lost at least half of their creatures receive this Morale until the round ends

- val: Morale, for example -2

### FIRST_LOSS_MORALE

After the first stack of affected hero is destroyed in a battle, the other stacks receive Morale from the start of the next round. Summoned creatures do not count

- val: Morale
- addInfo: number of rounds

### LOSSES_RETURN

After a victory, a share of the lost creatures returns to affected hero. Only the kind whose losses were worth most counts

- val: share in percent, rounded down

### FALLEN_BECOME_SKELETONS

After a victory, each living kind of creature of which nothing is left in the army of affected hero leaves Skeletons

- val: share in percent, rounded down

### TOWN_VISIT_GOLD

A town of the same player pays Gold when affected hero arrives, each town once a week. An item counts only if the hero wore it when the day began

- val: Gold

### VISIT_MOVEMENT

Affected hero recovers Movement with the first visit of a day to a town, a shrine or a place that teaches. An item counts only if the hero wore it when the day began

- val: Movement

### EMPTY_TOWN_GOLD

Each town of the player in which no hero stands brings Gold every day. Use with the propagator PLAYER

- val: Gold

### GUARDED_TREASURE

Affected hero receives more Gold and resources from guarded treasure places

- val: additional share in percent

### LEVEL_OFFER_SWAP

Affected hero may exchange one of the offered Skills once at each new level, like a hero with Quick Study

### MIRRORED_SPELL

When a battle against a hero begins, affected hero can cast one of their combat spells that is not in the own spellbook, until the battle ends: the one with the highest level

- val: highest level of the spell

### BORROWED_SPELL

Affected hero can cast this spell without knowing it

- subtype: spell

### WEEKLY_OPENING_SPELL

The first battle of affected hero in each week opens with this spell. An item counts only if the hero wore it when the day began

- subtype: spell
- val: duration in rounds

### KEEPS_LAST_SPELL

After a victory, the last helpful spell that affected hero cast in it is kept. It opens the next battle of the hero on all creatures that it can help

- val: duration in rounds

### KEPT_SPELL

The spell that waits for the next battle of a hero with KEEPS_LAST_SPELL

- subtype: spell

### HATES_LEVEL

Affected unit deals more damage when attacking creatures of a level

- subtype: creatureLevel1 to creatureLevel7
- val: additional damage in percent

### RETALIATION_DAMAGE

Affected unit deals more damage when it retaliates while it Holds

- val: additional damage in percent

### OPPORTUNITY_ATTACKS

Affected unit can make more attacks of opportunity in each round

- val: number of attacks

### MELEE_SWEEP

A melee attack or retaliation of affected unit also hits the healthiest other enemy next to its target

- val: share in percent

### ROUND_MENDING

At the start of each round, the living stack of affected hero that misses the most Health heals. The fallen do not return

- val: Health added to the Spell Power of the hero

### FALLEN_ENEMIES_RISE

When a living enemy stack is destroyed, Skeletons rise for affected hero until the battle ends. The remains are used up. Summoned creatures do not count

- val: share in percent, rounded down

### MANA_FROM_FALLEN

Affected hero recovers Mana for each destroyed enemy stack, up to the maximum. Summoned creatures do not count

- val: Mana

### EXECUTION_DREAD

When the troops of affected hero destroy an enemy stack in melee, all other enemies lose Morale until the battle ends. Summoned creatures do not count

- val: Morale lost each time
- addInfo: the most Morale that they can lose

### FIRST_SPELL_POWER

The first spell that affected hero casts in a battle has more Spell Power and ignores some Magic Resistance

- val: Spell Power
- addInfo: points of Magic Resistance that the spell ignores

### ELEMENT_SPELL_SLOW

Damaging spells of the element also cast Basic Slow on the enemies that they hurt

- subtype: spellElementAir, spellElementEarth, spellElementFire or spellElementWater
- val: rounds

### LENT_PERK

The affected hero has a perk without having chosen it, as long as the hero has the Skill of the perk at the rank that the perk requires

- stacking: full identifier of the perk, such as `new-horizons:offense.executioner`
- val: 1
- addInfo: 1 if an item lends the perk only when the hero wore it at dawn. Use it for perks that act on the adventure map

### LENT_PERK_CHOICE

The affected hero may choose one Basic perk of a Skill known at Expert rank, in the list of perks of that Skill. The game lends it as LENT_PERK. The hero may choose another one each week

### SUPPLY_RATING

Increases the Supply rating of the affected hero

- val: points of Supply

### HATES_DEPLETED

Affected unit deals more damage when attacking a stack that has fewer than half of its creatures

- val: additional damage in percent

### FORTIFICATION_DAMAGE_RECEIVED

Changes the damage that the towers and the moat of a town deal to the affected unit

- val: change in percent, negative for less damage

### FIRST_SPELL_COST

Changes the price of the first spell that the affected hero casts in each battle

- val: change in Mana, negative for a lower price. A spell always costs at least 1 Mana

### SMALL_LOSSES_RETURN

After a victory a share of the lost creatures of low levels returns to the affected hero

- val: share in percent of each kind of creature, rounded down
- addInfo: highest level of these creatures

### HOMELAND_REGALIA

The Skill of the affected hero's own town is stronger: a little less than one rank, and one effect of its own. The numbers for the nine Skills are in `lib/entities/hero/HomelandRegalia.h`.

- val: 1

### FIRST_ORDER_LASTS

The first Command that the affected hero gives in each battle also holds through the next round, like the Commands of a hero with the perk Iron Will.

- val: 1

### HOLDING_RETALIATIONS

Affected units can retaliate more often each round while they Hold.

- val: number of additional retaliations

### OPENING_CATAPULT

When the affected hero attacks a town with walls, the hero's Catapult fires once before the battle begins.

- val: 1

### CHANGED_ELEMENT_DAMAGE

After a damaging spell of one element, the affected hero's next damaging spell of a different element deals more damage. It adds to ELEMENTAL_SPELL_DAMAGE.

- val: additional damage, percentage

### ENEMY_FIRST_SPELL_COST

The first spell that the enemy hero casts in each battle costs more Mana. The spellbook shows the higher price.

- val: additional price, percentage. 100 - the spell costs twice its Mana

### SUMMONED_CREATURE_HEALTH

Creatures that the spells of the affected hero summon have more Health. Their number does not change. Copies made by Phantom Army do not count

- val: additional Health in percent

### WOUNDED_STACKS_MENDING

At the start of each round the living stacks of the affected hero that lost the largest share of their starting Health recover Health. Fallen creatures return, up to the number at the start of the battle. A destroyed stack does not return, and a summoned stack only heals its wounds

- val: share of the starting Health of the stack (number of creatures at the start of the battle × Health), in percent
- addInfo: number of stacks

### CREATURE_WEEKLY_GROWTH

Towns of the player who owns the affected hero grow more of a creature each week. The largest value among the heroes of the player counts

- subtype: creature identifier
- val: additional growth in percent

### CREATURE_RECRUITMENT_COST

Changes the Gold that the affected hero pays for one kind of creature. It adds to RECRUITMENT_COST

- subtype: creature identifier
- val: change in percent, negative for a lower price

### SPELL_EFFECTIVENESS

Combat spells of the affected hero have a stronger effect: damage, healing, bonuses and penalties

- subtype: `spellsHelpful` or `spellsHarmful`. Damaging spells are harmful
- val: additional effectiveness in percent

### HELPFUL_SPELLS_STAY

Temporary effects of helpful spells that the side of the affected hero cast cannot be dispelled or burned away. They still end with their duration

### SPELL_DAMAGE_MENDS_UNDEAD

A share of the damage that the spells of the affected hero deal to enemies returns as Health to the undead stack of the hero that lost the most Health. Fallen creatures of the stack rise again; a destroyed stack does not

- val: share of the damage in percent

### SPELL_STREAK_EFFECTIVENESS

Each spell that the affected hero casts makes the later spells of the same battle more effective. Both spells of a Double Cast count; a spell that comes by itself, such as the one of Divine Mandate, does not

- val: additional effectiveness for each spell cast before, in percent
- addInfo: the most that all spells together add, in percent

### ABILITY_CHANCE_PERCENT

Abilities of the affected creature that trigger by chance when it hits do so more often: spells after an attack, Death Stare, petrification, double damage and the like

- val: percent that is added to the chance; 20 makes a chance of 10% one of 12%. No chance exceeds 100%

### KILL_DAMAGE

Each attack or retaliation of the affected stack that kills at least one enemy creature gives it more damage for the rest of the battle

- val: additional damage for each such attack, in percent
- addInfo: the most that all attacks together add, in percent

### CAST_ROUND_DAMAGE

The affected creature deals more damage from the moment its hero casts a spell until the end of that round. A spell that comes by itself, such as the one of Divine Mandate, does not count

- val: additional damage in percent

### SPELL_OPENS_WOUNDS

An enemy stack that a damaging spell of the affected hero has hurt takes more damage from the creatures of the hero until the round ends

- val: additional damage in percent

### SPELL_WOUND

The mark that SPELL_OPENS_WOUNDS leaves on a stack. Only creatures of the player who cast the spell deal more damage

- val: additional damage in percent

### FREE_ORDERS

In each round of a battle the affected hero gives Commands that do not use the Hero Action. They never pay for a stance

- val: number of these Commands

### ROUND_ENTANGLE

At the start of each round the Entangle spell of the affected hero holds the fastest enemy stack that walks. It costs neither Mana nor the Hero Action and does not count as a spell that the hero has cast

- val: how many rounds the stack is held

### ENCHANTED_ATTACK

Creatures of the affected hero can make an enchanted attack or shot when the player chooses it. It costs the hero Mana equal to half the level of the creature, rounded up. Retaliations are never enchanted, and war machines cannot make one

- val: damage bonus of the attack, percentage

### ORDER_DAMAGE

Adds to the percentage of a stance or a Command of the affected hero

- subtype: `orderPressTheAttack` or `orderStandReady`
- val: points added to the percentage

### SPELL_DURATION

Changes duration of timed spells cast by affected hero

- val: additional duration, turns
- subtype: optional, identifier of affected spells, or all if not set. `spellsHelpful` and `spellsHarmful` cover the helpful or harmful spells of the hero that last a number of rounds

### SPELL

Allows affected heroes to cast specified spell, even if this spell is banned in map options or set to "special".

- subtype: spell identifier
- val: skill level mastery (0 - 3)

### SPELLS_OF_LEVEL

Allows affected heroes to cast any spell of specified level. Does not grant spells banned in map options.

- subtype: spell level, in form "spellLevelX" where X is desired level (1-5)

### SPELLS_OF_SCHOOL

Allows affected heroes to cast any spell of specified school. Does not grant spells banned in map options.

- subtype: spell school

### GENERATE_RESOURCE

Affected heroes will add specified resources amounts to player treasure on new day

- subtype: resource identifier
- val: additional daily income

### CREATURE_GROWTH

Increases weekly growth of creatures in affected towns (Legion artifacts)

- val: number of additional weekly creatures
- subtype: dwelling level, in form `creatureLevelX` where X is desired level (1-7)

### CREATURE_GROWTH_PERCENT

Increases weekly growth of creatures in affected towns (Statue of Legion)

- val: additional growth, percentage

### BATTLE_CAN_FLEE

Controls whether affected hero can retreat from combat. Values of all bonuses of this type are summed up, and retreating is blocked if the sum is negative. When defending a town, bonuses of the town are summed up as well - Village Hall provides -10, locking the defender in. Casting a spell in first combat rounds as attacker subtracts another 10.

- val: -100 blocks retreating in a way that can not be overcome by any bonus (Shackles of War), -10 blocks a single case, +10 allows to overcome a single restriction (Escape Tunnel)

### BATTLE_CAN_SURRENDER

Controls whether affected hero can surrender. Works in the same way as `BATTLE_CAN_FLEE`, with an additional restriction of 10 if enemy army has no hero to negotiate with. Hero that can not retreat can never surrender either.

- val: see `BATTLE_CAN_FLEE`

### SIEGE_SORTIE

Town building bonus (New Horizons Secret Tunnel). During a siege of the town, a defending melee stack that does not fly and starts inside the walls may attack from a hex outside them. Its path passes the wall line, gate and moat, costs normal movement, and the stack returns to its starting hex after the attack. Ordinary movement is unaffected.

### RESISTANCE

Grants Melee, Ranged or Magic Resistance. All sources of the same Resistance add up and the total is capped at 50%. No damage calculation reads this bonus yet.

- subtype: `resistanceMelee`, `resistanceRanged` or `resistanceMagic`
- val: Resistance in basis points (`2500` is 25%)
- valueType: only `ADDITIVE_VALUE` (the default). A Resistance bonus with another value type or with an `effectRange` is reported as an error and not loaded.

### RESISTANCE_PENETRATION

Damage dealt by the affected unit or hero ignores part of the target's Resistance of the given kind. The amount is subtracted after the 50% cap on Resistance; the total applied to one damage instance is limited by the game rules. No damage calculation reads this bonus yet.

- subtype: `resistanceMelee`, `resistanceRanged` or `resistanceMagic`
- val: ignored Resistance in basis points (`1000` is 10 percentage points)
- valueType: only `ADDITIVE_VALUE`, without `effectRange`, as for `RESISTANCE`

### MAGIC_SHOT

Marks a shooter whose shots are magical: under the Resistance rules they are measured against a reference Defense and meet the target's Magic Resistance. No shipped creature has this bonus yet and no damage calculation reads it.

### SPELL_GROUNDING

Hero spells of the given New Horizons spell level or lower deal no damage to the affected unit. It is not an immunity: the other effects of the spell still apply. No shipped creature has this bonus yet and no damage calculation reads it.

- val: highest spell level that deals no damage. Several sources do not add up: the largest value applies.

### BEAST_ABILITY

An ability or perk of the Fortress Skill Handling of Hazardous Beasts. The Skill ranks grant the abilities to their creature lines with creature limiters, and perks strengthen them. The rules read only the total potency (`lib/battle/BeastAbility.h`); below 100 the ability is absent.

- subtype: `cannibalism`, `caudalAutotomy`, `parasitism`, `livingStone`, `deathIncarnate`, `oviposition`, `immortalFlesh`, `patientStalkers`, `leechingParasites`, `naturalVenom`, `domestication` or `survivalOfTheFittest`
- val: potency in percent. The unlocking rank or perk gives 100; a strengthening perk adds to it (+50 is one and a half times the effect).

### IGNORES_OPPORTUNITY_ATTACKS

The unit's moves never provoke attacks of opportunity. Overwatch and the rule that a shooter next to an enemy cannot shoot are unchanged. (Permanent Shadow gives it to Dungeon creatures.)

### NEGATE_ALL_NATURAL_IMMUNITIES

Negates all natural immunities for affected stacks. (Orb of Vulnerability)

- subtype:
  - immunityBattleWide: Entire battle will be affected by bonus
  - immunityEnemyHero: Only enemy hero will be affected by bonus
- val: for `immunityBattleWide`, the percentage of Magic Resistance that creatures keep. With 0 nothing protects them; with a higher value a creature that is immune to a spell takes it as one with 50% Magic Resistance

### OPENING_BATTLE_SPELL

In battle, army affected by this bonus will cast spell at the very start of the battle. Spell is always cast at expert level.

- subtype: spell identifier
- val: duration of the spell, in rounds
- addInfo - spell mastery level (1 - Basic, 3 - Expert)

### FREE_SHIP_BOARDING

Heroes affected by this bonus will not lose all movement points when embarking or disembarking ship. Movement points are converted depending on max land and water movement range.

### WHIRLPOOL_PROTECTION

Heroes affected by this bonus won't lose army when moving through whirlpool

### FORCE_NEUTRAL_ENCOUNTER_STACK_COUNT

When the hero engages neutral creatures, this bonus forces the number of stacks that the neutral army will be split into.

- val: the neutral army will be split into (0 – enable weighted mode using addInfo)
- addInfo – [W1, W2, W3, W4, W5, W6, W7]
- W1–W7 – weights for generating 1–7 stacks when val = 0; missing entries are treated as 0.

## Creature bonuses

### STACK_HEALTH

Increases maximum hit point of affected units

- val: additional hit points to gain

### STACKS_SPEED

Increases movement speed of units in battle

- val: additional movement speed points

### CREATURE_DAMAGE

Increases base damage of creature in battle

- subtype:
  - creatureDamageMin: increases only minimal damage
  - creatureDamageMax: increases only maximal damage
  - creatureDamageBoth: increases both minimal and maximal damage
- val: additional damage points

### SHOTS

Increases starting amount of shots that unit has in battle

- val: additional shots

## Creature abilities

## Creature Natures

### LIVING

Affected unit is considered to be alive. Automatically granted to any unit that does not have any other creature nature bonus

Living units can be affected by TRANSMUTATION, and by the lifeDrain and soulSteal combat scripts

### NON_LIVING

Creature nature bonus. Affected unit is considered to not be alive and not affected by morale and certain spells

### MECHANICAL

Creature nature bonus. Affected unit is considered to not be alive and not affected by morale and certain spells but should be repairable from engineers (HotA Factory).

### GARGOYLE

Creature nature bonus. Affected unit is considered to be a gargoyle and not affected by certain spells

### UNDEAD

Creature nature bonus. Affected unit is considered to be undead, which makes it immune to many effects, not affected by morale, and also reduce morale of allied living units.

### SIEGE_WEAPON

Creature nature bonus. Affected unit is considered to be a siege machine and can not be raised, healed, have morale or move. All War Machines should have this bonus.

## Static abilities and immunities

### DRAGON_NATURE

Affected unit is dragon. This bonus provides no effects on its own, but is used as limiter for Mutare specialty

### KING

Affected unit will take more damage from units under Slayer spell effect

- val: required skill mastery of Slayer spell to affect this unit

### NO_LUCK

Affected units can not receive good or bad luck

### NO_MORALE

Affected units can not receive good or bad morale

### CPU_CONTROLLED

Player cannot control the affected unit by default. Note: uses custom behavior logic that is not coming from battle AI.

## Combat abilities

### FLYING

Affected unit can fly on the battlefield

- subtype:
  - movementFlying: creature will fly (slowly move across battlefield)
  - movementTeleporting: creature will instantly teleport to destination, skipping movement animation.

### SHOOTER

Affected unit can shoot

### CHARGE_IMMUNITY

Affected unit is immune to JOUSTING ability of (ie. Champions).

### ADDITIONAL_ATTACK

Affected unit can perform additional attacks. Attacked unit will retaliate after each attack if able.

- val: number of additional attacks to perform

### UNLIMITED_RETALIATIONS

Affected unit will always retaliate if able (Royal Griffin)

### ADDITIONAL_RETALIATION

Affected unit can retaliate multiple times per turn (basic Griffin)

- val: number of additional retaliations

### JOUSTING

Affected unit will deal more damage based on movement distance (Champions)

- val: additional damage per passed tile, percentage

### VULNERABLE_FROM_BACK

DEPRECATED. The core `damage/vulnerableFromBack` damage calculator patch implements it.

When affected unit is attacked from behind, it will receive more damage when attacked and will not turn around to face the attacker

- val: additional damage for attacks from behind, percentage (0-100)

### HATE

Affected unit will deal more damage when attacking specific creature

- subtype - identifier of hated creature, ie. `genie`
- val - additional damage, percentage

### HATES_FACTION

Affected unit will deal more damage when attacking creatures of a faction

- subtype - identifier of the faction
- val - additional damage, percentage

### HATES_TRAIT

DEPRECATED. The core `damage/hatesTrait` damage calculator patch implements it.

Affected unit will deal more damage when attacking unit that has specific bonus. Note that this bonus has no assigned description. To make it visible in creature window UI, make sure to provide custom description for such bonus.

- subtype - identifier of hated bonus, ie. `UNDEAD`
- val - additional damage, percentage

Example: Unit deals 50% more damage to any target that has UNDEAD bonus

```json
	"hatesUndead" : {
		"type" : "HATES_TRAIT",
		"subtype" : "UNDEAD",
		"val" : 50
	}
```

### SPELL_LIKE_ATTACK

Affected unit ranged attack will use animation and range of specified spell (Magog, Lich)

- subtype: spell identifier
- val: spell mastery level

### ATTACKS_ALL_ADJACENT

The affected unit attacks all adjacent units (Hydra). Only the unit that has been directly targeted will attempt to retaliate. If the unit is hypnotised, it will attack its former allies instead.

### THREE_HEADED_ATTACK

The affected unit will attack units located on the hexed to the left and right of the targeted tile (Cerberus). Only the unit that has been directly targeted will attempt to retaliate.
Potentially deprecated. Consider using the more flexible [MULTIHEX_ENEMY_ATTACK](#multihex_unit_attack) instead with custom icon and description.

### TWO_HEX_ATTACK_BREATH

The affected unit will also attack the hex located directly behind the targeted hex (Dragons). Only the unit that has been directly targeted will attempt to retaliate.
Potentially deprecated. Consider using the more flexible [MULTIHEX_UNIT_ATTACK](#multihex_unit_attack) instead with custom icon and description.

### WIDE_BREATH

The affected unit will attack any units in the hexes surrounding the attacked hex.
Deprecated. Please use [MULTIHEX_UNIT_ATTACK](#multihex_unit_attack) instead with custom icon and description.

### PRISM_HEX_ATTACK_BREATH

Similar to `TWO_HEX_ATTACK_BREATH`, but affecting two additional hexes in a triangular formation from the target hex.
Deprecated. Please use [MULTIHEX_UNIT_ATTACK](#multihex_unit_attack) instead with custom icon and description.

### LONG_WEAPON

The affected unit will always perform a melee attack from two hexes away as long as there is exactly one empty hex between attacker and target (`attacker -> empty hex -> victim`).

- If attacker is adjacent to the defender, this bonus does **not** extend range and attack is resolved as normal melee.
- Attacks performed at two-hex range do **not** allow retaliation.

### MULTIHEX_UNIT_ATTACK

The affected unit attacks all units, friendly or not, located on specified hexes in addition to the primary target. Only the unit that has been directly targeted will attempt to retaliate.

- addInfo: A list of strings describing which hexes this unit will attack, computed from the attacker's position. The possible values are: `F` (front), `L` (left), `R` (right), `B` (back). See below for more examples.

Examples:

- H3 Dragon Breath: `[ "FF" ]` – dragons also attack the hex located two hexes in front of the dragon's head.
- H3 Cerberus three-headed attack: `[ "L", "R" ]` - Cerberus also attacks the hexes one hex to the left and right of itself.
- Prism Breath (mods): `[ "FL", "FF", "FR" ]` — a more powerful version of Dragon Breath; all units behind the target are attacked.

This is how all tiles can be referenced in the event of a frontal attack (green is the attacker and red is the defender). The hex on which defender is located is always included unconditionally.

![MULTIHEX_UNIT_ATTACK frontal attack hexes indexing](../../images/Bonus_Multihex_Attack_Horizontal.svg)

In the case of a double-wide unit that can attack hexes to the left and right (e.g. Cerberi), the left or right hex may end up inside the attacker in certain attack configurations. To avoid this, the hex that ends up inside the unit will be 'pushed' one hex forward. This does not affect single-wide units. See below for reference:

![MULTIHEX_UNIT_ATTACK vertical attack hexes indexing](../../images/Bonus_Multihex_Attack_Vertical.svg)

### MULTIHEX_ENEMY_ATTACK

The affected unit will attack all enemies located on the specified hexes, in addition to its primary target. Only the unit that has been directly targeted will attempt to retaliate. If the unit is hypnotised, it will attack its former allies instead.

- addInfo: see [MULTIHEX_UNIT_ATTACK](#multihex_unit_attack) for a detailed description.

### MULTIHEX_ANIMATION

The bonus does not affect the mechanics. If the affected unit hits any non-primary targets located on the specified tiles, the unit will play an alternative attack animation if one is present.

If this bonus is not present, the unit will always use the alternative attack animation whenever its attack hits any unit other than the primary target.

- addInfo: see [MULTIHEX_UNIT_ATTACK](#multihex_unit_attack) for a detailed description.

### RETURN_AFTER_STRIKE

Affected unit can return to his starting location after attack (Harpies)

### ENEMY_DEFENCE_REDUCTION

Affected unit will ignore specified percentage of attacked unit defense (Behemoth)

- val: amount of defense points to ignore, percentage

### GENERAL_DAMAGE_REDUCTION

Affected units will receive reduced damage from attacks by other units

- val: damage reduction, percentage
- subtype:
  - damageTypeMelee: only melee damage will be reduced
  - damageTypeRanged: only ranged damage will be reduced
  - damageTypeAll: all damage will be reduced

### DAMAGE_RECEIVED_CAP

DEPRECATED. The core `damage/damageReceivedCap` damage calculator patch implements it.

Limits maximal damage received by affected units based on max hp (HotA war machines)

- val: maximal damage limit, percentage of max hp

### PERCENTAGE_DAMAGE_BOOST

Affected units will deal increased damage when attacking other units

- val: damage increase, percentage
- subtype:
  - damageTypeMelee: only melee damage will increased
  - damageTypeRanged: only ranged damage will increased

### GENERAL_ATTACK_REDUCTION

Affected units will deal reduced damage when attacking other units (Blind or Paralyze spells)

- val: damage reduction, percentage

### DEFENSIVE_STANCE

Affected units will receive increased bonus to defense while defending

- val: additional bonus to defense, in skill points

### NO_DISTANCE_PENALTY

Affected unit will have no distance penalty when shooting. Does not negates wall penalties in sieges

### NO_MELEE_PENALTY

Affected ranged unit will deal full damage in melee attacks

### NO_WALL_PENALTY

Affected unit will deal full damage when shooting over walls in sieges. Does not negates distance penalty

### FREE_SHOOTING

Affected unit can use ranged attack even when blocked by enemy unit, like with Bow of the Sharpshooter relic

- subtype: `bonusSubtype.freeShootingNoPenalty` (default) - unit may also shoot at units standing next to it, like with Bow of the Sharpshooter relic
- subtype: `bonusSubtype.freeShootingExceptAdjacent` - units standing next to affected unit can only be attacked in melee, like HotA Steel Elves

If unit has both variants of this bonus, `bonusSubtype.freeShootingNoPenalty` takes priority. Bonus with no subtype set behaves as `bonusSubtype.freeShootingNoPenalty`.

### BLOCKS_RETALIATION

Affected unit will never receive retaliations when attacking

### SOUL_STEAL

DEPRECATED. Configs and saves declaring it are converted to the [soulSteal](../Lua/Combat_Event_Scripts.md#soulsteal) combat script on load, so existing content keeps working, but new content should declare the script directly:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "soulSteal",
	"val" : 1,
	"addInfo" : { "permanent" : true }
}
```

`val` keeps its meaning, and `permanent` replaces the `soulStealPermanent` / `soulStealBattle` subtypes. Two such bonuses now both take effect, where the two subtypes used to be mutually exclusive.

### TRANSMUTATION

DEPRECATED. Configs and saves declaring it are converted to the [transmutation](../Lua/Combat_Event_Scripts.md#transmutation) combat script on load, so existing content keeps working, but new content should declare the script directly:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "transmutation",
	"val" : 40,
	"addInfo" : { "transmuteBy" : "health", "creature" : "core:goldGolem" }
}
```

`val` keeps its meaning, `transmuteBy` of `"health"` / `"count"` replaces the `transmutationPerHealth` / `transmutationPerUnit` subtypes, and `creature` replaces `addInfo`. Without `creature` the victim is transformed into the creature of the attacker, as before.

### TRANSMUTATION_IMMUNITY

Affected unit can not be transmuted by the `transmutation` combat script

### SUMMON_GUARDIANS

DEPRECATED. Configs and saves declaring it are converted to the [summonGuardians](../Lua/Combat_Event_Scripts.md#summonguardians) combat script on load, so existing content keeps working, but new content should declare the script directly:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "summonGuardians",
	"val" : 50,
	"addInfo" : { "creature" : "core:woodElf" }
}
```

`creature` replaces the old subtype, while `val` keeps its meaning.

### RANGED_RETALIATION

Affected units will retaliate against ranged attacks, if able

### BLOCKS_RANGED_RETALIATION

Affected unit will never receive counterattack in ranged attacks. Counters RANGED_RETALIATION bonus

### FIRST_STRIKE

Affected unit will retaliate before enemy attacks, if able

- subtype:
  - damageTypeMelee: only melee attacks affected
  - damageTypeRanged: only ranged attacks affected. Note that unit also requires ability to retaliate in ranged, such as RANGED_RETALIATION bonus
  - damageTypeAll: any attacks are affected

### SHOOTS_ALL_ADJACENT

Affected unit will attack units on all hexes that surround attacked hex in ranged attacks

### DESTRUCTION

DEPRECATED. Configs and saves declaring it are converted to the [destruction](../Lua/Combat_Event_Scripts.md#destruction) combat script on load, so existing content keeps working, but new content should declare the script directly:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "destruction",
	"val" : 20,
	"addInfo" : { "killBy" : "percentage", "amount" : 10 }
}
```

`val` keeps its meaning. The old subtype becomes `killBy` - `destructionKillPercentage` maps to `"percentage"` and `destructionKillAmount` to `"count"` - and the old `addInfo` becomes `amount`.

### LIMITED_SHOOTING_RANGE

Affected unit can use ranged attacks only within specified range

- val: max shooting range in hexes
- addInfo: optional, range at which ranged penalty will trigger (default is 10)

### FEROCITY

Affected unit will attack additional times if killed creatures in target unit during attacking (including ADDITIONAL_ATTACK bonus attacks)

- val: amount of additional attacks (negative number will reduce number of unperformed attacks if any left)
- addInfo: optional, amount of creatures needed to kill (default is 1)

### ENEMY_ATTACK_REDUCTION

DEPRECATED. The core `damage/enemyAttackReduction` damage calculator patch implements it.

Affected unit will ignore specified percentage of attacked unit attack (Nix)

- val: amount of attack points to ignore, percentage

### REVENGE

DEPRECATED. The core `damage/revenge` damage calculator patch implements it.

Affected unit will deal more damage based on percentage of self health lost compared to amount on start of battle (formula: `square_root((total_unit_count + 1) * 1_creature_max_health / (current_whole_unit_health + 1_creature_max_health) - 1)`. Result is then multiplied separately by min and max base damage of unit and result is additive bonus to total damage at end of calculation)

## Special abilities

### CATAPULT

Affected unit can attack walls during siege battles (Cyclops)

- subtype: spell that describes attack parameters

### CATAPULT_EXTRA_SHOTS

Defines spell mastery level for spell used by CATAPULT bonus

- subtype: affected spell
- val: spell mastery level to use

### MANUAL_CONTROL

Hero can control war machine affected by this bonus

- subtype: creature identifier of affected war machine
- val: chance to control unit, percentage

### CHANGES_SPELL_COST_FOR_ALLY

Affected units will decrease spell cost for their hero (Mage). If multiple units have this bonus only best value will be used

- val: reduction in mana points.

### CHANGES_SPELL_COST_FOR_ENEMY

Affected units will increase spell cost for enemy hero (Silver Pegasus). If multiple units have this bonus only best value will be used

- val: increase in mana points.

### SPELL_RESISTANCE_AURA

All units adjacent to affected unit will receive additional spell resistance bonus. If multiple adjacent units have this bonus only best value will be used

- val: additional resistance bonus, percentage

### HP_REGENERATION

Affected unit will regenerate portion of its health points on its turn.

- val: amount of health points gained per round

### MANA_DRAIN

Affected unit will drain specified amount of mana points from enemy hero on each turn

val: spell points per turn to take

### MANA_CHANNELING

Affected unit will give his hero specified portion of mana points spent by enemy hero

- val: spell points to give, percentage

### LIFE_DRAIN

DEPRECATED. Configs and saves declaring it are converted to the [lifeDrain](../Lua/Combat_Event_Scripts.md#lifedrain) combat script on load, so existing content keeps working, but new content should declare the script directly:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "lifeDrain",
	"val" : 100
}
```

### DOUBLE_DAMAGE_CHANCE

Affected unit has chance to deal double damage on attack (Death Knight)

- val: chance to trigger, percentage
- effectRange: optional, limits the chance to melee (`ONLY_MELEE_FIGHT`) or ranged (`ONLY_DISTANCE_FIGHT`) attacks

### FEARFUL

Affected unit has chance to freeze in fear and entirely skip its turn (Azure Dragons)

- val: chance for the unit to freeze in fear

### HEALER

Affected unit acts as healing tent and can heal allied units on each turn

- subtype: identifier of spell that will be used for healing action

### FIRE_SHIELD

DEPRECATED. Configs and saves declaring it are converted to the [fireShield](../Lua/Combat_Event_Scripts.md#fireshield) combat script on load, so existing content keeps working, but new content should declare the script directly:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "fireShield",
	"val" : 20,
	"stacking" : "fireShield"
}
```

`val` keeps its meaning. The `stacking` group is what core content uses to keep a unit that has fire shield twice - from its own ability and from the spell - burning attackers only for the stronger of the two.

### MAGIC_MIRROR

If affected unit is targeted by a spell it will reflect spell to a random enemy unit

- val: chance to trigger, percentage

### ACID_BREATH

REMOVED. The engine no longer implements it and, unlike the other retired abilities, declaring it is **not** converted automatically - a bonus of this type does nothing and is reported as a warning on load. Two existing bonuses replace it, and the pair has to be declared by hand:

```json
"acidBreath" : {
    "type" : "SPELL_AFTER_ATTACK",
	"subtype" : "acidBreathDamage",
	"val" : 20
},
"acidBreathDamage" : {
    "type" : "SPECIFIC_SPELL_POWER",
	"subtype" : "acidBreathDamage",
	"val" : 25
}
```

The old `addInfo` (chance to trigger) becomes the `val` of the SPELL_AFTER_ATTACK bonus, and the old `val` (damage per creature) becomes the `val` of the SPECIFIC_SPELL_POWER bonus, which the spell multiplies by the size of the attacking stack exactly as the ability used to.

Note that the defence reduction half of the rust dragon's acid breath was always separate, and is unaffected - it is a SPELL_AFTER_ATTACK bonus for the `acidBreath` spell.

### DEATH_STARE

DEPRECATED. Configs and saves declaring it are converted to the [deathStare](../Lua/Combat_Event_Scripts.md#deathstare) combat script on load, so existing content keeps working, but new content should declare the script directly:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "deathStare",
	"val" : 10,
	"addInfo" : { "situation" : "melee" }
}
```

`val` keeps its meaning. The old subtype becomes the `situation` parameter and the old `addInfo` becomes `spell`:

| Old subtype | `situation` |
| ----------- | ----------- |
| `deathStareGorgon` | `"melee"` |
| `deathStareNoRangePenalty` | `"ranged"` |
| `deathStareRangePenalty` | `"rangedDistancePenalty"` |
| `deathStareObstaclePenalty` | `"rangedWallPenalty"` |
| `deathStareRangeObstaclePenalty` | `"rangedDistanceAndWallPenalty"` |
| `deathStareCommander` | `"commander"` |

### SPECIAL_CRYSTAL_GENERATION

If player has affected unit under his control in any army, he will receive additional 3 crystals on new week (Crystal Dragons)

### NO_SPELLCAST_BY_DEFAULT

Affected unit will not use spellcast as default attack option

## Creature spellcasting and activated abilities

### SPELLCASTER

Affected units can cast a spell as targeted action (Archangel, Faerie Dragon). Use CASTS bonus to specify how many times per combat creature can use spellcasting (counter is shared with other bonuses like ADJACENT_SPELLCASTER). Use SPECIFIC_SPELL_POWER, CREATURE_SPELL_POWER or CREATURE_ENCHANT_POWER bonuses to set spell power. SPECIFIC_SPELL_RANGE bonus can be used to limit range of spell.

- subtype: spell identifier
- val: spell mastery level
- addInfo: weighted chance to select this spell. Can be omitted for always available spells

### ENCHANTER

Affected unit will cast specified spell before his turn (Enchanter)

- val - spell mastery level
- subtype - spell identifier
- addInfo - cooldown before next cast, in number of turns

### RANDOM_SPELLCASTER

Affected unit can cast randomly selected beneficial spell on its turn (Master Genie)

- val - spell mastery level

### ADJACENT_SPELLCASTER

Affected units can walk and cast spell at target unit (like HotA engineers). Empty hexes are not currently supported. Use CASTS bonus to specify how many times per combat creature can cast spell (counter is shared with other bonuses like SPELLCASTER). Use SPECIFIC_SPELL_POWER, CREATURE_SPELL_POWER or CREATURE_ENCHANT_POWER bonuses to set spell power.

- subtype: spell identifier
- val: spell mastery level

### CASTS

Determines how many times per combat affected creature can cast its targeted spell

- val: number of casts available per combat

### SPELL_AFTER_ATTACK

- subtype - spell id, eg. spell.iceBolt
- val - chance (percent)
- addInfo - \[X, Y, Z\]
  - X - spell mastery level (1 - Basic, 3 - Expert)
  - Y = 0 - all attacks, 1 - shot only, 2 - melee only
  - Z (optional) - layer for multiple SPELL_AFTER_ATTACK bonuses and multi-turn casting. Empty or value less than 0 = not participating in layering. When enabled - spells from specific layer will not be cast until target has all spells from previous layer on him. Spell from last layer is on repeat if none of spells on lower layers expired.

### SPELL_BEFORE_ATTACK

- subtype - spell id
- val - chance %
- addInfo - \[X, Y, Z\]
  - X - spell mastery level (1 - Basic, 3 - Expert)
  - Y = 0 - all attacks, 1 - shot only, 2 - melee only
  - Z (optional) - layer for multiple SPELL_BEFORE_ATTACK bonuses and multi-turn casting. Empty or value less than 0 = not participating in layering. When enabled - spells from specific layer will not be cast until target has all spells from previous layer on him. Spell from last layer is on repeat if none of spells on lower layers expired.

### SPECIFIC_SPELL_POWER

- value: Used for Thunderbolt and Resurrection cast by units (multiplied by stack size). Also used for Healing secondary skill (for core:spell.firstAid used by First Aid tent)
- subtype - spell id

### SPECIFIC_SPELL_RANGE

- value: Can be used to limit range of spells casted by creatures.
- subtype - spell id

### CREATURE_SPELL_POWER

- value: Spell Power of offensive spell cast unit, multiplied by 100. ie. Faerie Dragons have value fo 500, which gives them 5 Spell Power for each unit in the stack.

### CREATURE_ENCHANT_POWER

- val: Total duration of spells cast by creature, in turns

### REBIRTH

Affected stack will resurrect after death

- val - percent of total stack HP restored, not rounded. For instance, when 4 Phoenixes with Rebirth chance of 20% die, there is 80% chance than one Phoenix will rise.
- subtype:
  - rebirthRegular: Phoenix, as described above.
  - rebirthSpecial: At least one unit will always rise (Sacred Phoenix)

### ENCHANTED

DEPRECATED. Configs and saves declaring it are converted to the [enchanted](../Lua/Combat_Event_Scripts.md#enchanted) combat script on load, so existing content keeps working, but new content should declare the script directly:

```json
{
	"type" : "COMBAT_EVENT_TRIGGER",
	"subtype" : "enchanted",
	"addInfo" : { "spell" : "core:bless", "level" : 2, "massive" : true }
}
```

`spell` replaces the old subtype, while `level` and `massive` replace the single `val` that packed both - this script has no magnitude, so it leaves `val` unused. Several such bonuses for the same spell each apply at their own level, where the bonus took the highest level of the group for all of them.

## Spell immunities

### LEVEL_SPELL_IMMUNITY

Affected unit is immune to all spell with level below or equal to value of this bonus

- val: level of spell up to which this unit is immune to
- addInfo: if set to 1, this will be "absolute immunity" that can not be negated by Orb of Vulnerability

### MAGIC_RESISTANCE

Affected unit has a chance to resist hostile spell and avoid its effects

- val: chance to trigger, percentage

### SPELL_DAMAGE_REDUCTION

Affected unit receives decreased damage from spells of specific school (Golems)

- val: reduction to damage, percentage
- subtype - spell school identifier

### MORE_DAMAGE_FROM_SPELL

Affected unit receives increased damage from specific spell

- val: increase to damage, percentage
- subtype: spell identifier

### MIND_IMMUNITY

Affected creature is immune to all mind spells and receives reduced damage from Mind Elemental

### SPELL_IMMUNITY

Affected unit is completely immune to effects of specific spell

- subtype: identifier of spell to which unit is immune

### SPELL_SCHOOL_IMMUNITY

Affected unit is immune to all spells of a specified spell school

- subtype: spell school to which this unit is immune to

### RECEPTIVE

Affected unit can be affected by all friendly spells even it would be normally immune to such spell.

## Spell effects

### POISON

Unit affected by poison will lose 10% of max health every combat turn, up to `val`. After that, effect ends.

- val - max health penalty from poison possible

### SLAYER

Affected unit will deal increased damage to creatures with KING bonus

- val: skill mastery of Slayer spell, only creatures with lower or equal value of KING bonus are affected

### FORGETFULL

Affected unit has its ranged attack power reduced (Forgetfulness)

- val: percentage by which ranged damage is reduced. A value of 100 disables ranged attacks entirely

### NOT_ACTIVE

Affected unit can not act and is excluded from turn order (Blind, Stone Gaze, Paralyze)

- subtype: spell that caused this effect, optional

### ALWAYS_MINIMUM_DAMAGE

Affected creature always deals its minimum damage

- val: additional decrease to unit's minimum damage, points. Can not reduce damage to zero

### ALWAYS_MAXIMUM_DAMAGE

Affected creature always deals its maximum damage. If unit is also affected by ALWAYS_MINIMUM_DAMAGE then only additional bonus to damage will be applied

- val: additional increase to unit's maximum damage, points

### ATTACKS_NEAREST_CREATURE

Affected unit can not be controlled by player and instead it will attempt to move and attack nearest unit, friend or foe

### IN_FRENZY

Affected unit's defense is reduced to 0 and is transferred to attack with specified multiplier

- val: multiplier factor with which defense is transferred to attack (percentage)

### HYPNOTIZED

Affected unit is considered to be hypnotized and will be controlled by enemy player

### NO_RETALIATION

Affected unit will never retaliate to an attack (Blind, Paralyze)

## Others

### NEGATIVE_EFFECTS_IMMUNITY

Affected unit is immune to all negative spells of specified spell school

- subtype: affected spell school

### BLOCK_MAGIC_ABOVE

Blocks casting spells of the level above specified one in battles affected by this bonus

- val: level above which spellcasting is blocked

### BLOCK_ALL_MAGIC

Blocks casting of all spells in battles affected by this bonus

### BLOCK_CREATURE_MAGIC

Blocks casting of all magical spells and abilities by creatures in battles affected by this bonus. Non-magical abilities, such as Death Stare, are not affected

### BLOCK_NATIVE_TERRAIN_BONUS

Prevents creatures from receiving bonuses of their native terrain in battles affected by this bonus, eg. Cursed Ground

### GENERAL_DAMAGE_PREMY

Affected unit will deal more damage in all attacks (Adela specialty)

- val: additional damage, percentage

### DISGUISED

Affected heroes will be under effect of Disguise spell, hiding some of their information from opposing players

- val: spell mastery level

### VISIONS

Affected heroes will be under effect of Visions spell, revealing information of enemy objects in specific range

- val: multiplier to effect range. Information is revealed within (val \* hero spell power) range
- subtype:
  - visionsMonsters: reveal information on monsters,
  - visionsHeroes: reveal information on heroes,
  - visionsTowns: reveal information on towns

### BLOCK_MAGIC_BELOW

Blocks casting spells of the level below specified one in battles affected by this bonus

- val: level below which spellcasting is blocked

### BIND_EFFECT

Dummy bonus that acts as marker for Dendroid's Bind ability

- addInfo: ID of stack that have bound the unit

### PHYSICAL_AFFLICTION

Effect-neutral marker identifying a bodily affliction on an affected creature.
It does not deal damage or apply the affliction by itself. The marker belongs to
the same affliction group as the effect bonus it describes: use the same
`sourceType`, `sourceID`, and `duration` (and `turns` when timed). A consumer can
use `sourceType` plus `sourceID` to identify one application, and `duration` to
ensure the marker follows that application's lifecycle.

- `val`: leave at zero; the marker carries no numeric gameplay effect
- `addInfo.kind`: required, non-empty string naming an explicit bodily identity
  such as `poison`, `disease`, or `bleeding`. Other explicitly named physical
  afflictions may use their own stable identity.
- `addInfo.applicationOrder`: optional non-negative integer, defaulting to `0`;
  used to order eligible physical afflictions when a mechanic removes only one

Example metadata:

```json
"addInfo" : {
    "kind" : "bleeding",
    "applicationOrder" : 4
}
```

This marker is not a spell-effect classifier. A magical spell effect only counts
as a physical affliction when its application explicitly supplies this marker;
general negative effects and all `SPELL_EFFECT` bonuses are not physical by
default.

### THIEVES_GUILD_ACCESS

Increases amount of information available in affected thieves guild (in town or in adventure map tavern). Does not affects adventure map object "Den of Thieves". You may want to use PLAYER_PROPAGATOR with this bonus to make its effect player wide.

- val: additional number of 'levels' of information to grant access to

### ARTIFACT_GROWING

Internal bonus, do not use

### ARTIFACT_CHARGE

Consumable bonus. Used to perform actions specified by a charged artifact.

- val: number of charges

### DISINTEGRATE

When a unit affected by this bonus dies, no corpse is left behind

### INVINCIBLE

The unit affected by this bonus cannot be targeted by attacks or affected by negative spells.

### UNIT_DEFENDING

Bonus that is automatically granted to unit whenever unit uses defend action in battle. Has no gameplay effects, however mods can use presence of this bonus to provide abilities that are active while unit is defending using limiter

### MARKETPLACE_ACCESS

Increases amount of counted marketplaces when trading in town. You may want to use PLAYER_PROPAGATOR with this bonus to make its effect player wide.

- val: additional number of 'marketplaces' to reduce costs

### SURRENDER_MARKETPLACE_ACCESS

Allows affected hero or player to open a marketplace after failing to pay surrender cost, sell resources, and retry surrender payment. This can be granted by artifacts, global/per-hero game config bonuses, or other bonus sources.

### DIPLOMACY_ARMY_STRENGTH_MULTIPLIER

Changes army strength of affected hero as seen by neutral creatures deciding whether to join or to flee, and as reported by Thieves Guild. Actual army strength of the hero remains unchanged.

- val: army strength multiplier, in percentage. 100 - unchanged, 300 - three times stronger, 50 - two times weaker. Multiple bonuses of this type are multiplied with each other

### DEITYOFFIRE

Enforce the "week of" to a special creature. If this bonus is existing multiple times, it's randomly selected from all bonus sources.

- val: how many additional creatures should generated
- subtype - id of creature
