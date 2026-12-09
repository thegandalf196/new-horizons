/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsConfluxSpecialtyPresentation.h"
#include "NewHorizonsConfluxSpecialties.h"
#include "NewHorizonsLivingInferno.h"
#include "NewHorizonsOrdinaryCreatureSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsSpecialtyArtwork.h"
#include "CHero.h"
#include "../../mapObjects/CGHeroInstance.h"

namespace newHorizonsHeroes
{
namespace
{
std::string confluxBasisPointText(int value)
{
	std::string result = std::to_string(value / 100);
	if(value % 100)
	{
		result += "." + std::to_string(value % 100 / 10);
		if(value % 10)
			result += std::to_string(value % 10);
	}
	return result + "%";
}

bool confluxNewCreaturePresentation(const std::string & key, const ConfluxSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:aenain" && rules.stormHerald)
	{
		const auto & row = *rules.stormHerald;
		result.name = "Storm Herald";
		result.creature = CreatureID::AIR_ELEMENTAL;
		result.description = std::string(row.shots > 0 ? "Air Elementals become shooters with "
			+ std::to_string(row.shots) + " shots. " : "")
			+ "Each ranged hit by Air or Storm Elementals chains to up to "
			+ std::to_string(std::min(row.maximumJumps, row.jumps + level / row.levelsPerAdditionalJump))
			+ " other enemy stacks at full damage. Each jump chooses the nearest enemy not yet hit by that shot, "
			"breaking ties by unit identity. Jumps spend no extra ammunition and trigger no retaliation. Starts at "
			+ std::to_string(row.jumps) + " jump, plus 1 per " + std::to_string(row.levelsPerAdditionalJump)
			+ " hero levels, capped at " + std::to_string(row.maximumJumps) + ".";
	}
	else if(key == "core:ciele" && rules.avleesGift)
	{
		const auto & row = *rules.avleesGift;
		const int protection = std::min(row.maximumProtectionPercent,
			row.baseProtectionPercent + (level - 1) * row.protectionPercentPerLevel);
		result.name = "Avlee's Gift";
		result.creature = CreatureID(CreatureID::decode("core:pixie"));
		result.description = "Pixies and Sprites gain " + std::to_string(protection)
			+ "% physical and magical protection, "
			+ std::to_string(std::min(row.maximumRetaliations, row.retaliations + level / row.levelsPerAdditionalRetaliation))
			+ " extra retaliations, +" + std::to_string(row.speed) + " Speed and +"
			+ confluxBasisPointText(row.damagePercent * (100 + (level - 1) * row.percentOfBasePerLevel))
			+ " physical damage. Protection starts at " + std::to_string(row.baseProtectionPercent) + "%, plus "
			+ std::to_string(row.protectionPercentPerLevel) + " percentage point per further level, capped at "
			+ std::to_string(row.maximumProtectionPercent) + "%. Retaliations gain 1 per "
			+ std::to_string(row.levelsPerAdditionalRetaliation) + " levels, capped at " + std::to_string(row.maximumRetaliations)
			+ ". Damage starts at +" + std::to_string(row.damagePercent) + "%, growing by "
			+ std::to_string(row.percentOfBasePerLevel) + "% of that level-1 bonus per further level.";
	}
	else if(key == "core:inteus" && rules.childOfFlame)
	{
		const auto & row = *rules.childOfFlame;
		result.name = "Child of Flame";
		result.creature = CreatureID(CreatureID::decode("core:firebird"));
		result.description = "Firebirds gain one native Rebirth at " + std::to_string(row.firebirdRebirthPercent)
			+ "% of their original creatures. Phoenixes add "
			+ std::to_string(std::min(row.maximumPhoenixBonusPercent, level * row.phoenixBonusPercentPerLevel))
			+ " percentage points to their native Rebirth share. The Phoenix bonus grows by "
			+ std::to_string(row.phoenixBonusPercentPerLevel) + " percentage point per hero level, capped at +"
			+ std::to_string(row.maximumPhoenixBonusPercent) + ".";
	}
	else
		return false;
	return true;
}

bool confluxRetainedPresentation(const CHero & hero, const JsonNode & development, const ConfluxSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	const auto key = hero.getJsonKey();
	if(rules.levelScaling && (key == "core:pasis" || key == "core:ignissa" || key == "core:monere"))
		return resolveOrdinaryCreatureSpecialtyPresentation(hero, development, result, level);
	if(key == "core:thunar" && rules.stonecallerGrowth)
	{
		if(!resolveOrdinaryCreatureSpecialtyPresentation(hero, development, result, level))
			return false;
		const auto & row = *rules.stonecallerGrowth;
		result.name = "Stonecaller";
		result.creature = CreatureID(CreatureID::decode("core:earthElemental"));
		result.description = "Earth and Magma Elementals become shooters with 12 shots and no melee penalty. Their ranged damage gains +"
			+ std::to_string(std::min(row.maximumDamagePercent, level * row.damagePercentPerLevel))
			+ "%, growing by " + std::to_string(row.damagePercentPerLevel) + "% per hero level, capped at +"
			+ std::to_string(row.maximumDamagePercent) + "%.";
	}
	else if(key == "core:lacus" && rules.undertowGrowth)
	{
		if(!resolveOrdinaryCreatureSpecialtyPresentation(hero, development, result, level))
			return false;
		const auto & row = *rules.undertowGrowth;
		result.name = "Undertow";
		result.creature = CreatureID(CreatureID::decode("core:waterElemental"));
		result.description = "Each ordinary creature strike that hits a Water or Ice Elemental stack grants it +"
			+ std::to_string(level >= row.increasedLevel ? row.increasedDefensePerHit : row.defensePerHit)
			+ " Creature Defense for the combat, without a total cap. Zero damage and ordinary retaliation qualify. Starts at +"
			+ std::to_string(row.defensePerHit) + " per hit, rising to +" + std::to_string(row.increasedDefensePerHit)
			+ " at hero level " + std::to_string(row.increasedLevel) + ".";
	}
	else if(key == "core:erdamon" && rules.earthshaper)
	{
		if(!resolveOrdinaryCreatureSpecialtyPresentation(hero, development, result, level))
			return false;
		const auto & row = *rules.earthshaper;
		result.name = "Earthshaper";
		result.creature = CreatureID(CreatureID::decode("core:earthElemental"));
		result.description = "Earth and Magma Elementals gain +"
			+ std::to_string(row.healthPercent * (100 + (level - 1) * row.percentOfBasePerLevel) / 100)
			+ "% maximum HP and +" + std::to_string(row.defense * (100 + (level - 1) * row.percentOfBasePerLevel) / 100)
			+ " Creature Defense, including legally summoned stacks. HP adds to Greater Essence. Starts at +"
			+ std::to_string(row.healthPercent) + "% HP and +" + std::to_string(row.defense) + " Defense, each growing by "
			+ std::to_string(row.percentOfBasePerLevel) + "% of its level-1 bonus per further hero level.";
	}
	else if(key == "core:kalt" && rules.risingTideGrowth)
	{
		if(!resolveOrdinaryCreatureSpecialtyPresentation(hero, development, result, level))
			return false;
		const auto & row = *rules.risingTideGrowth;
		result.name = "Rising Tide";
		result.creature = CreatureID(CreatureID::decode("core:waterElemental"));
		result.description = "Each native Water or Ice Elemental stack gains "
			+ std::to_string(row.creaturesPerRound + level / row.levelsPerAdditionalCreature)
			+ " temporary creatures at each round start. Starts at " + std::to_string(row.creaturesPerRound)
			+ ", plus 1 per " + std::to_string(row.levelsPerAdditionalCreature) + " hero levels. Borrowed forms pause growth without backpay. "
			"Temporary creatures disappear after combat.";
	}
	else if(key == "core:fiur" && rules.livingInfernoGrowth
		&& resolveLivingInfernoPresentation(hero, development, result))
	{
		const int growth = rules.livingInfernoGrowth->percentOfBasePerLevel;
		result.description += " Trail damage grows by " + std::to_string(growth)
			+ "% of its level-1 value per further hero level, currently +" + std::to_string((level - 1) * growth) + "%.";
	}
	else
		return false;
	return true;
}

bool confluxSpellPresentation(const std::string & key, const ConfluxSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:luna" && rules.wallOfFlame)
	{
		const auto & row = *rules.wallOfFlame;
		result.name = "Wall of Flame";
		result.artwork = detail::resolvedSpecialtyArtwork(key, detail::SpecialtyArtworkFamily::Spell, "core:fireWall");
		result.spell = SpellID::FIRE_WALL;
		result.description = "Fire Wall lasts " + std::to_string(row.extraRounds) + " more round and deals "
			+ std::to_string(std::min(row.maximumDamagePercent, level * row.damagePercentPerLevel))
			+ "% more Spell Power damage. The damage bonus grows by " + std::to_string(row.damagePercentPerLevel)
			+ "% per hero level, capped at " + std::to_string(row.maximumDamagePercent) + "%.";
	}
	else if(key == "core:labetha" && rules.earthsinger)
	{
		const auto & row = *rules.earthsinger;
		result.name = "Earthsinger";
		result.spell = SpellID::QUICKSAND;
		result.description = "Earthquake and Quicksand gain "
			+ std::to_string(std::min(row.maximumPotencyPercent, level * row.potencyPercentPerLevel))
			+ "% stronger Spell Power effects, growing by " + std::to_string(row.potencyPercentPerLevel)
			+ "% per hero level, capped at " + std::to_string(row.maximumPotencyPercent)
			+ "%. A stack trapped by Labetha's Quicksand cannot move for "
			+ std::to_string(std::min(row.maximumQuicksandHoldRounds, row.quicksandHoldRounds + level / row.levelsPerAdditionalHoldRound))
			+ " extra rounds but may attack adjacent enemies, shoot or cast. Starts at " + std::to_string(row.quicksandHoldRounds)
			+ " extra round, plus 1 per " + std::to_string(row.levelsPerAdditionalHoldRound) + " hero levels, capped at "
			+ std::to_string(row.maximumQuicksandHoldRounds) + ".";
	}
	else
		return false;
	return true;
}

bool confluxAdventurePresentation(const std::string & key, const ConfluxSpecialtyRules & rules,
	int level, const CGHeroInstance * captured, SpecialtyPresentation & result)
{
	if(key == "core:brissa" && rules.battleTested)
	{
		const auto & row = *rules.battleTested;
		result.name = "Battle-Tested";
		result.primarySkill = PrimarySkill::SPELL_POWER;
		result.description = "Each won combat grants Brissa +" + std::to_string(row.spellPowerPerVictory)
			+ " permanent Spell Power, up to a total of " + std::to_string(row.maximumSpellPowerPerLevel)
			+ " times her hero level, currently " + std::to_string(row.maximumSpellPowerPerLevel * level)
			+ ". Defeat, retreat and surrender give nothing.";
		if(captured)
			result.description += " Spell Power earned through Battle-Tested so far is " + std::to_string(captured->getBattleTestedSpellPower()) + ".";
	}
	else if(key == "core:gelare" && rules.ancientTomes)
	{
		const auto & row = *rules.ancientTomes;
		const auto points = row.percentPerLevel == 1 ? " percentage point" : " percentage points";
		result.name = "Connoisseur of Ancient Tomes";
		result.artwork = detail::identitySpecialtyArtwork(key, "ancientTomes");
		result.summary = "Purchases spell scrolls at the House of Wisdom at a " + std::to_string(row.basePercent)
			+ "% discount, increased by " + std::to_string(row.percentPerLevel) + points + " per hero level, up to "
			+ std::to_string(row.maximumPercent) + "%.";
		result.description = result.summary + " At level " + std::to_string(level) + " the discount is "
			+ std::to_string(row.at(level)) + "%.";
	}
	else if(key == "core:gelare" && rules.wiseBenefactor) // Retired; a capture that holds it keeps playing it.
	{
		const auto & row = *rules.wiseBenefactor;
		result.name = "Wise Benefactor";
		result.description = "Each newly learned spell grants Gelare " + std::to_string(row.goldPerSpellLevel)
			+ " Gold times its spell level, increased by " + std::to_string((level - 1) * row.goldBonusPercentPerLevel)
			+ "%. The bonus grows by " + std::to_string(row.goldBonusPercentPerLevel)
			+ "% per further hero level. The final reward rounds down once. Starting spells give no Gold.";
	}
	else if(key == "core:grindan" && rules.goldNose)
	{
		const auto & row = *rules.goldNose;
		result.name = "Gold Nose";
		result.description = "Gold piles Grindan picks up grant " + confluxBasisPointText(row.at(level) * 10)
			+ " extra Gold, computed separately from other reward multipliers. Starts at " + confluxBasisPointText(row.base * 10)
			+ ", plus " + confluxBasisPointText(row.perLevel * 10) + " per further hero level, capped at "
			+ confluxBasisPointText(row.maximum * 10) + ".";
	}
	else
		return false;
	return true;
}
}

bool resolveConfluxSpecialtyPresentation(const CHero & hero, const JsonNode & development,
	const CGHeroInstance * captured, SpecialtyPresentation & result)
{
	const auto rules = confluxSpecialtyRules(development);
	const int level = captured ? std::max(1, static_cast<int>(captured->level)) : 1;
	const auto key = hero.getJsonKey();
	if(!confluxNewCreaturePresentation(key, rules, level, result)
		&& !confluxRetainedPresentation(hero, development, rules, level, result)
		&& !confluxSpellPresentation(key, rules, level, result)
		&& !confluxAdventurePresentation(key, rules, level, captured, result))
		return false;
	// Connoisseur of Ancient Tomes keeps its authored sentence as the summary and its current value as details.
	if(key != "core:gelare" || !rules.ancientTomes)
		result.summary = result.description;
	return true;
}
}
