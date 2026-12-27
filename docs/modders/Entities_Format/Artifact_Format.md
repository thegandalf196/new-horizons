# Artifact Format

Artifact bonuses use [Bonus Format](../Bonus_Format.md)

## Random pool exclusions

Game settings can exclude artifact identifiers from generated random pools without
removing the artifact definitions or explicitly authored items:

```json
{
    "artifacts": {
        "randomPoolExclusions": ["core:tomeOfAirMagic"]
    }
}
```

Use fully qualified identifiers (`mod:artifact`, including `core:` for built-in
artifacts), so installed mods cannot change how a name resolves.
The default is an empty array. A map or template can override the list, including
with `[]` to clear it. The effective list is captured for a new game and saved;
saves predating this feature retain an empty exclusion list. RMG quest-artifact
selection uses the effective template/map setting during generation.

The policy applies to generated artifact pools, including random map placeholders,
merchant stock, and random reward filters. Explicit artifact identifiers in map
placements or reward expressions remain authored choices, including identifiers
inside `anyOf`. This setting does not change artifact effects, erase inventory
items, or replace the separate map allowed-artifact restrictions.

## Merchants that stock what a kingdom collects

```json
{
    "artifacts": {
        "merchantsStockCollections": true
    }
}
```

At the start of each week, the Artifact Merchant of a town keeps one of its slots for a
missing part of a combination artifact that the heroes of its owner have started. It takes
the combination with the fewest missing parts (then the lowest artifact index), and of that
the first missing part that the map allows and the random pool does not exclude. A combination
without such a part is passed over for the next closest one; if none has one, the slot is an
ordinary one. The choice is stored for the week. Off in `config/gameConfig.json`; New Horizons turns it on in
`config/newHorizonsArtifacts.json`.

## Required data

In order to make functional artifact you also need:

- Icon for hero inventory (1 image)
- Icon for popup windows (1 image, optional)
- Animation for adventure map (1 animation)

## Format

```json
{
	// Type of this artifact - creature, hero or commander
	"type": ["HERO", "CREATURE", "COMMANDER"] 
	
	// TREASURE, MINOR, MAJOR, RELIC, SPECIAL
	"class": "TREASURE",
	
	// Slot(s) to which this artifact can be put, if applicable
	// SHOULDERS, NECK, RIGHT_HAND, LEFT_HAND, TORSO, RIGHT_RING, LEFT_RING, FEET, MISC1, MISC2, MISC3, MISC4,
	// MACH1, MACH2, MACH3, MACH4, SPELLBOOK, MISC5
	// MISC, RING 
	"slot":	"HEAD", 
	"slot":	[ "LEFT_HAND", "RIGHT_HAND" ],

	// Slots that the artifact closes while a hero wears it, besides its own. They must be free when it is put on.
	// A combined artifact closes such slots of its parts too. Used for items that take both hands.
	"alsoOccupies": [ "LEFT_HAND" ],

	// Cost of this artifact, in gold
	"value": 12000, 

	"text":
	{
		// Name of the artifact
		"name": "Big Sword",
		
		// Long description of this artifact
		"description": "Big sword gived +10 attack to hero",
		
		// Text that visible on picking this artifact on map
		"event": "On your travel, you stumble upon big sword. You dust it off and stick in your backpack"
	},
	"graphics":
	{
		// Base 44x44 image for this artifact, used for example in hero screen
		"image": "BigSword.png",

		// Large 58x64 image, used for campaign scenario bonus selection
		"scenarioBonus": "BigSword_large.png",

		// def file for adventure map (preferred size: 64x32)
		"map": "BigSword.def"
	},

	// Bonuses provided by this artifact using bonus system
	// If hero equips multiple instances of the same artifact, their effect will not stack
	"bonuses":
	{
		Bonus_1,
		Bonus_2
	},
	
	// Bonuses provided by every instance of this artifact using bonus system
	// These bonuses will stack if hero equips multiple instances of this artifact
	"instanceBonuses":
	{
		Bonus_1,
		Bonus_2
	},

	// Optional, list of components for combinational artifacts
	"components": 
	[
		"artifact1",
		"artifact2",
		"artifact3"
	],
	
    // Optional, by default is false. Set to true if components are supposed to be fused.
	// When artifact is fused, all its components are removed and hero receives fused artifact in their place.
	// As result of this, fused artifact:
	// - can not be disassembled
	// - unlike combined artifacts, fused artifact does not locks slots of its components
	// - does not inherits bonuses from its constituent parts
	"fusedComponents" : true,

	// Creature id to use on battle field. If set, this artifact is war machine
	"warMachine" : "some.creature" 

	// If set to true, artifact won't spawn on a map without water
	"onlyOnWaterMap" : false,

	// TODO: document
	"growing" : {
		"bonusesPerLevel" : {},
		"thresholdBonuses" : {},
	}

	// Optional, used for artifacts with charges.
	"charged" : {
    // Artifact discharging action
    // SPELLCAST - Consumes a charge for each spellcast. Applies to every spell added through the "bonuses" section.
    // BATTLE - Consumes one charge per battle.
    // BUILDING (not implemented)
    "usageType": "BATTLE",
    // Optional, by default is false. Remove when fully discharged
    "removeOnDepletion" : true,
    // Optional, by default is 0. Default starting charge amount.
    "startingCharges" : 2,
	}
}
```
