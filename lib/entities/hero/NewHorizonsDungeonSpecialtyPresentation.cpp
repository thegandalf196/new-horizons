/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSpecialtyArtwork.h"
#include "OrdinaryCreatureSpecialtyRegistry.h"
#include "NewHorizonsDungeonSpecialtyPresentation.h"
#include "NewHorizonsDungeonSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "CHero.h"
#include "../../mapObjects/CGHeroInstance.h"

namespace newHorizonsHeroes
{
namespace
{
std::string dungeonBasisPointText(int value)
{
	std::string result = std::to_string(value / 100);
	if(value % 100)
	{
		result += "." + std::to_string((value % 100) / 10);
		if(value % 10)
			result += std::to_string(value % 10);
	}
	return result + "%";
}

bool dungeonCreaturePresentation(const std::string & key, const DungeonSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:lorelei" && rules.featheredFeint)
	{
		const auto & row = *rules.featheredFeint;
		const int attacks = std::min(row.maximumAttacks, row.attacks + level / row.levelsPerAdditionalAttack);
		result.name = "Feathered Feint";
		result.artwork = detail::ordinaryCreatureSpecialtyArtwork(key);
		result.creature = CreatureID(CreatureID::decode("core:harpy"));
		result.description = "After a Harpy or Harpy Hag completes an attack-and-return, the next "
			+ std::to_string(attacks) + " attacks against its victim this round by other friendly stacks receive no ordinary retaliation. "
			"Starts at " + std::to_string(row.attacks) + " attack, plus 1 per "
			+ std::to_string(row.levelsPerAdditionalAttack) + " hero levels, capped at " + std::to_string(row.maximumAttacks) + ".";
	}
	else if(key == "core:ajit" && rules.mutatedBrood)
	{
		const auto & row = *rules.mutatedBrood;
		const int value = std::min(row.maximumAttackDefense, row.attackDefense + level / row.levelsPerAdditionalPoint);
		result.name = "Mutated Brood";
		result.creature = CreatureID(CreatureID::decode("core:beholder"));
		result.description = "Beholders and Evil Eyes become flying melee fighters with Reach " + std::to_string(row.reach)
			+ ", no ammunition and no shooter melee penalty. Their reach attack hits one target and receives no ordinary retaliation. "
			"Paralyzing Gaze still suppresses the victim's next ordinary retaliation. They gain +" + std::to_string(value)
			+ " Attack and Defense, starting at +" + std::to_string(row.attackDefense) + ", plus 1 per "
			+ std::to_string(row.levelsPerAdditionalPoint) + " hero levels, capped at +" + std::to_string(row.maximumAttackDefense) + ".";
	}
	else if(key == "core:synca" && rules.toxicSting)
	{
		const auto & row = *rules.toxicSting;
		const int chance = std::min(row.maximumChancePercent, row.baseChancePercent + (level - 1) * row.chancePercentPerLevel);
		result.name = "Toxic Sting";
		result.artwork = detail::ordinaryCreatureSpecialtyArtwork(key);
		result.creature = CreatureID(CreatureID::decode("core:manticore"));
		result.description = "Manticores and Scorpicores have a " + std::to_string(chance)
			+ "% chance to inflict physical Poison after a primary melee hit causes positive body Health loss, including retaliation. "
			"Poison begins at one quarter of that loss and escalates over three activations. Native paralysis is unchanged. Starts at " + std::to_string(row.baseChancePercent)
			+ "%, plus " + std::to_string(row.chancePercentPerLevel) + " percentage point per further hero level, capped at "
			+ std::to_string(row.maximumChancePercent) + "%.";
	}
	else
		return false;
	return true;
}

bool dungeonAdventurePresentation(const std::string & key, const DungeonSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:damacon" && rules.goldSniffer)
	{
		const auto & row = *rules.goldSniffer;
		const int percent = std::min(row.maximumGoldBonusPercent * 100,
			row.goldBonusPercent * 100 + (level - 1) * row.goldBonusBasisPointsPerLevel);
		result.name = "Gold Sniffer";
		result.description = "Weekly Water Wheel, Mystical Garden and Windmill payouts grant " + dungeonBasisPointText(percent)
			+ " extra Gold, rounded down to 10, or " + std::to_string(row.otherResources + level / row.levelsPerAdditionalResource)
			+ " extra of another resource. The Gold bonus grows by " + dungeonBasisPointText(row.goldBonusBasisPointsPerLevel)
			+ " per further hero level, capped at " + std::to_string(row.maximumGoldBonusPercent)
			+ "%. Other resources gain 1 more per " + std::to_string(row.levelsPerAdditionalResource)
			+ " hero levels. The extra payout uses the original reward and is not multiplied by Estates.";
	}
	else if(key == "core:gunnar" && rules.runningStart)
	{
		const auto & row = *rules.runningStart;
		const int initiative = std::min(row.maximumInitiativePerStepPercent * 100,
			row.initiativePerStepPercent * 100 + (level - 1) * row.initiativePerStepBasisPointsPerLevel);
		result.name = "Running Start";
		result.description = "At combat entry, each full " + std::to_string(row.movementStepPercent)
			+ "% of Gunnar's maximum daily land Movement still remaining gives his army +" + std::to_string(row.speedPerStep)
			+ " Speed and +" + dungeonBasisPointText(initiative) + " Initiative during round 1. Initiative per step grows by "
			+ dungeonBasisPointText(row.initiativePerStepBasisPointsPerLevel) + " per further hero level, capped at "
			+ std::to_string(row.maximumInitiativePerStepPercent) + "%.";
	}
	else if(key == "core:arlach" && rules.siegeSapper)
	{
		const auto & row = *rules.siegeSapper;
		result.name = "Siege Sapper";
		result.artwork = detail::identitySpecialtyArtwork(key, "siegeSapper");
		result.creature = CreatureID::BALLISTA;
		result.description = "Ballista shots ignore " + std::to_string(row.defenseIgnorePercent.at(level))
			+ "% of the target's Creature Defense, adding to Piercing Bolts up to "
			+ std::to_string(row.maximumCombinedDefenseIgnorePercent) + "%. Catapult structural damage increases by "
			+ std::to_string(row.structuralDamagePercent.at(level)) + "%. Both start at "
			+ std::to_string(row.defenseIgnorePercent.base) + "%, plus " + std::to_string(row.defenseIgnorePercent.perLevel)
			+ " percentage point per further hero level, capped at " + std::to_string(row.defenseIgnorePercent.maximum) + "%.";
	}
	else
		return false;
	return true;
}

bool dungeonSpellPresentation(const std::string & key, const DungeonSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:alamar" && rules.plaguebearer)
	{
		const auto & row = *rules.plaguebearer;
		result.name = "Plaguebearer";
		result.spell = SpellID(SpellID::decode("new-horizons:plague"));
		result.description = "Alamar's Plague never spreads to his own stacks and deals "
			+ std::to_string(std::min(row.maximumDamagePercent, level * row.damagePercentPerLevel))
			+ "% more damage. Damage grows by " + std::to_string(row.damagePercentPerLevel)
			+ "% per hero level, capped at " + std::to_string(row.maximumDamagePercent) + "%. He starts with Plague.";
	}
	else if(key == "core:jeddite" && rules.soulBinder)
	{
		const auto & row = *rules.soulBinder;
		result.name = "Soul Binder";
		result.spell = SpellID(SpellID::decode("new-horizons:soulChain"));
		result.description = "Soul Chain links " + std::to_string(level / row.levelsPerVictim)
			+ " additional secondary victims, gaining 1 per " + std::to_string(row.levelsPerVictim)
			+ " hero levels. Its echo damage increases by " + std::to_string(std::min(row.maximumEchoPercent, level * row.echoPercentPerLevel))
			+ "%, growing by " + std::to_string(row.echoPercentPerLevel) + "% per level to at most "
			+ std::to_string(row.maximumEchoPercent) + "%. He starts with Soul Chain.";
	}
	else if(key == "core:geon" && rules.mindtapManaPermille)
	{
		const auto & row = *rules.mindtapManaPermille;
		result.name = "Mindtap";
		result.description = "When an enemy hero casts a spell Geon knows, he gains " + dungeonBasisPointText(row.at(level) * 10)
			+ " of its Mana cost. Starts at " + dungeonBasisPointText(row.base * 10) + ", plus "
			+ dungeonBasisPointText(row.perLevel * 10) + " per further hero level, capped at "
			+ dungeonBasisPointText(row.maximum * 10) + ".";
	}
	else if(key == "core:deemer" && rules.stonefall)
	{
		const auto & row = *rules.stonefall;
		result.name = "Stonefall";
		result.spell = SpellID::METEOR_SHOWER;
		result.description = "Land Mine and Meteor Shower deal " + std::to_string(std::min(row.maximumDamagePercent, level * row.damagePercentPerLevel))
			+ "% more Spell Power damage, growing by " + std::to_string(row.damagePercentPerLevel)
			+ "% per hero level to at most " + std::to_string(row.maximumDamagePercent)
			+ "%. Deemer starts with Land Mine and learns Meteor Shower at hero level " + std::to_string(row.meteorShowerLevel) + ".";
	}
	else if(key == "core:sephinroth" && rules.crystallizedMana)
	{
		const auto & row = *rules.crystallizedMana;
		const int threshold = std::max(row.minimumManaPerCrystalPermille,
			row.manaPerCrystalPermille - (level - 1) * row.manaReductionPermillePerLevel);
		auto thresholdText = dungeonBasisPointText(threshold / 10);
		thresholdText.pop_back();
		auto reductionText = dungeonBasisPointText(row.manaReductionPermillePerLevel / 10);
		reductionText.pop_back();
		auto minimumText = dungeonBasisPointText(row.minimumManaPerCrystalPermille / 10);
		minimumText.pop_back();
		result.name = "Crystallized Mana";
		result.description = "After each combat, Sephinroth gains 1 Crystal per " + thresholdText
			+ " net Mana spent, up to " + std::to_string(row.maximumCrystal)
			+ " Crystals. The threshold falls by " + reductionText + " per further hero level, to a minimum of " + minimumText + " Mana.";
	}
	else if(key == "core:darkstorn" && rules.ironAndShadow)
	{
		const auto & row = *rules.ironAndShadow;
		result.name = "Iron and Shadow";
		result.description = "An enemy stack Darkstorn targets with a Shadow spell takes " + std::to_string(row.at(level))
			+ "% more physical damage from his creatures until the round ends. Starts at " + std::to_string(row.base)
			+ "%, plus " + std::to_string(row.perLevel) + "% per further hero level, capped at " + std::to_string(row.maximum) + "%.";
	}
	else
		return false;
	return true;
}
}

bool resolveDungeonSpecialtyPresentation(const CHero & hero, const JsonNode & development,
	const CGHeroInstance * captured, SpecialtyPresentation & result)
{
	const auto rules = dungeonSpecialtyRules(development);
	const int level = captured ? std::max(1, static_cast<int>(captured->level)) : 1;
	const auto key = hero.getJsonKey();
	if(!dungeonCreaturePresentation(key, rules, level, result)
		&& !dungeonAdventurePresentation(key, rules, level, result)
		&& !dungeonSpellPresentation(key, rules, level, result))
		return false;
	result.summary = result.description;
	return true;
}
}
