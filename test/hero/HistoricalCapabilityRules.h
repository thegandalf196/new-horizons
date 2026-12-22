/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/json/JsonNode.h"

/// Frozen V4 fixture, independent of installed current capability defaults.
inline JsonNode historicalCapabilityRulesV4()
{
	const std::string text = R"({
		"schemaVersion":1,"rulesetVersion":4,
		"classProfiles":{
			"core:knight":{"base":1025,"perLevel":55},
			"core:cleric":{"base":725,"perLevel":35},
			"core:ranger":{"base":950,"perLevel":50},
			"core:druid":{"base":650,"perLevel":30},
			"core:alchemist":{"base":875,"perLevel":45},
			"core:wizard":{"base":650,"perLevel":30},
			"core:demoniac":{"base":1025,"perLevel":55},
			"core:heretic":{"base":725,"perLevel":35},
			"core:deathknight":{"base":950,"perLevel":50},
			"core:necromancer":{"base":725,"perLevel":35},
			"core:overlord":{"base":1025,"perLevel":55},
			"core:warlock":{"base":725,"perLevel":35},
			"core:barbarian":{"base":1100,"perLevel":60},
			"core:battlemage":{"base":875,"perLevel":45},
			"core:beastmaster":{"base":1100,"perLevel":60},
			"core:witch":{"base":725,"perLevel":35},
			"core:planeswalker":{"base":875,"perLevel":45},
			"core:elementalist":{"base":650,"perLevel":30}
		},
		"leadership":{
			"globalScalePercent":100,"upgradeMultiplierPercent":100,"upgradeRounding":1,
			"creatureRequirements":{
				"core:pikeman":60,"core:archer":90,"core:swordsman":150,"core:griffin":220,
				"core:monk":320,"core:cavalier":450,"core:angel":650,
				"core:centaur":60,"core:dwarf":90,"core:woodElf":140,"core:pegasus":210,
				"core:dendroidGuard":280,"core:unicorn":420,"core:greenDragon":650,
				"core:gremlin":50,"core:stoneGargoyle":80,"core:ironGolem":140,"core:mage":300,
				"core:genie":240,"core:naga":450,"core:giant":650,
				"core:imp":50,"core:gog":90,"core:hellHound":150,"core:demon":220,
				"core:pitFiend":320,"core:efreet":430,"core:devil":650,
				"core:skeleton":45,"core:walkingDead":80,"core:wight":130,"new-horizons:ghost":130,
				"core:vampire":230,"core:lich":330,"core:blackKnight":470,"core:boneDragon":650,
				"core:troglodyte":55,"core:harpy":90,"core:beholder":140,"core:medusa":230,
				"core:minotaur":330,"core:manticore":430,"core:redDragon":650,
				"core:goblin":50,"core:goblinWolfRider":90,"core:orc":140,"core:ogre":250,
				"core:roc":300,"core:cyclop":450,"core:behemoth":650,
				"core:gnoll":55,"core:lizardman":90,"core:serpentFly":140,"core:basilisk":230,
				"core:gorgon":340,"core:wyvern":430,"core:hydra":650,
				"core:pixie":45,"core:sprite":45,"core:airElemental":250,"core:waterElemental":250,
				"core:fireElemental":250,"core:earthElemental":250,"core:psychicElemental":320,
				"core:magicElemental":320,"core:firebird":650,"core:phoenix":650,
				"core:rogue":90,"core:enchanter":380,"core:sharpshooter":170,
				"new-horizons:wisp":140,"new-horizons:wispUpgrade":140
			}
		},
		"siege":{
			"ballistaDamageMultiplier":[1,2,3,4],"siegeRating":[0,20,40,60],
			"outputs":{
				"ballistaDamage":{"base":50,"siegeCoefficientHalf":4},
				"catapultStructuralDamage":{"base":100,"siegeCoefficientHalf":6},
				"firstAidHealing":{"base":75,"siegeCoefficientHalf":6},
				"defensiveTowerDamage":{"base":60,"siegeCoefficientHalf":3}
			},"directControlChance":[0,100,100,100]
		},
		"warMachineShop":{
			"inventory":["core:ballista","core:ammoCart","core:firstAidTent"],
			"discountPercent":75,"roundingGold":50,
			"favoredMachineByFaction":{
				"core:castle":"core:ballista","core:dungeon":"core:ballista","core:conflux":"core:ballista",
				"core:tower":"core:ammoCart","core:inferno":"core:ammoCart","core:stronghold":"core:ammoCart",
				"core:rampart":"core:firstAidTent","core:necropolis":"core:firstAidTent","core:fortress":"core:firstAidTent"
			}
		}
	})";
	JsonNode result(text.data(), text.size(), "historical capability V4");
	result.setOverrideFlag(true); // A whole capture must not merge installed V5 fields.
	return result;
}

/// Current capability rules with the V4 class and creature numbers. The Capped
/// Leadership mode limits stacks only under the current rules; the frozen
/// numbers keep a test's authored limits independent of balance changes.
inline JsonNode currentCapabilityRulesWithV4Numbers()
{
	JsonNode result(JsonPath::builtin("config/newHorizonsCapabilities"));
	const auto numbers = historicalCapabilityRulesV4();
	result["classProfiles"] = numbers["classProfiles"];
	result["leadership"]["creatureRequirements"] = numbers["leadership"]["creatureRequirements"];
	result.setOverrideFlag(true);
	return result;
}

/// Frozen Command V5 capture from new-horizons commit 9b5fe8b47c.
/// Keep independent of installed defaults; preserve the complete historical JSON.
inline JsonNode historicalCapabilityRulesV5()
{
	const std::string text = R"HISTORICAL_V5({
	"schemaVersion": 1,
	"rulesetVersion": 5,
	"armyCommand": {
		"version": 1,
		"defaultStartingArmyVersion": 1,
		"classLevelIntervals": {
			"core:knight": 3,
			"core:cleric": 4,
			"core:ranger": 3,
			"core:druid": 4,
			"core:alchemist": 3,
			"core:wizard": 4,
			"core:demoniac": 3,
			"core:heretic": 4,
			"core:deathknight": 3,
			"core:necromancer": 4,
			"core:overlord": 3,
			"core:warlock": 4,
			"core:barbarian": 3,
			"core:battlemage": 4,
			"core:beastmaster": 3,
			"core:witch": 4,
			"core:planeswalker": 3,
			"core:elementalist": 4
		},
		"authorityRankBonuses": [0, 1, 2, 3],
		"enhancements": {
			"readiness": {"levelDivisor": 20, "multiplier": 1},
			"mobility": {"levelDivisor": 20, "multiplier": 1},
			"counterattack": {"levelDivisor": 20, "multiplier": 1},
			"weaponDrill": {"levelDivisor": 10, "multiplier": 1},
			"guardDrill": {"levelDivisor": 10, "multiplier": 1},
			"fortune": {"levelDivisor": 10, "multiplier": 1},
			"courage": {"levelDivisor": 10, "multiplier": 1},
			"endurance": {"levelDivisor": 10, "multiplier": 5},
			"warding": {"levelDivisor": 10, "multiplier": 5}
		},
		"authorityPerks": {
			"offensiveDrills": 2,
			"defensiveDrills": 2,
			"conditioning": 10,
			"battleReadiness": 1,
			"officerCorps": 2,
			"maneuverTraining": 1,
			"counterattackTraining": 1,
			"protectiveTraining": 10,
			"veteranCorps": 15,
			"grandMarshal": 10
		}
	},
	"skeletonTransformer": {
		"aggregateHealthPercent": 50
	},
	"siege": {
		"ballistaDamageMultiplier": [
			1,
			2,
			3,
			4
		],
		"siegeRating": [
			0,
			20,
			40,
			60
		],
		"outputs": {
			"ballistaDamage": {
				"base": 50,
				"siegeCoefficientHalf": 4
			},
			"catapultStructuralDamage": {
				"base": 100,
				"siegeCoefficientHalf": 6
			},
			"firstAidHealing": {
				"base": 75,
				"siegeCoefficientHalf": 6
			},
			"defensiveTowerDamage": {
				"base": 60,
				"siegeCoefficientHalf": 3
			}
		},
		"directControlChance": [
			0,
			100,
			100,
			100
		]
	},
	"warMachineShop": {
		"inventory": [
			"core:ballista",
			"core:ammoCart",
			"core:firstAidTent"
		],
		"discountPercent": 75,
		"roundingGold": 50,
		"favoredMachineByFaction": {
			"core:castle": "core:ballista",
			"core:dungeon": "core:ballista",
			"core:conflux": "core:ballista",
			"core:tower": "core:ammoCart",
			"core:inferno": "core:ammoCart",
			"core:stronghold": "core:ammoCart",
			"core:rampart": "core:firstAidTent",
			"core:necropolis": "core:firstAidTent",
			"core:fortress": "core:firstAidTent"
		}
	},
	"artifactManaRegeneration": {
		"core:charmOfMana": {
			"minimum": 5,
			"percent": 5
		},
		"core:talismanOfMana": {
			"minimum": 10,
			"percent": 10
		},
		"core:mysticOrbOfMana": {
			"minimum": 15,
			"percent": 15
		}
	},
	"glyphsOfFearAura": {
		"radius": 8,
		"morale": -1
	}
}
)HISTORICAL_V5";
	JsonNode result(text.data(), text.size(), "historical capability V5");
	result.setOverrideFlag(true); // A whole capture must not merge installed current fields.
	return result;
}
