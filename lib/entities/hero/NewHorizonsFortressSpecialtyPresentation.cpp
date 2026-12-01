/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSpecialtyArtwork.h"
#include "NewHorizonsFortressSpecialtyPresentation.h"
#include "NewHorizonsFortressSpecialties.h"
#include "NewHorizonsOrdinaryCreatureSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "CHero.h"
#include "../../mapObjects/CGHeroInstance.h"

namespace newHorizonsHeroes
{
namespace
{
std::string fortressBasisPointText(int value)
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

bool fortressCombatPresentation(const std::string & key, const FortressSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:tazar" && rules.holdout)
	{
		const int bonus = *rules.holdout * (100 + 3 * (level - 1)) / 100;
		result.name = "Holdout";
		result.description = "Bulwark of the Mire's protection for Tazar's Defending stacks increases by "
			+ fortressBasisPointText(bonus * 10) + ". Starts at 20%, growing by 3% of that level-1 bonus per further hero level. "
			"Total physical protection remains capped at 75%. Pre-emptive strikes and reflection retain their ordinary values.";
	}
	else if(key == "core:alkin" && rules.stoneGaze)
	{
		const auto & row = *rules.stoneGaze;
		result.name = "Stone Gaze";
		result.creature = CreatureID(CreatureID::decode("core:gorgon"));
		result.description = "Gorgons and Mighty Gorgons gain " + fortressBasisPointText(row.at(level))
			+ " additional chance for their native Death Stare. Starts at " + fortressBasisPointText(row.base)
			+ ", plus " + fortressBasisPointText(row.perLevel) + " per further hero level, capped at "
			+ fortressBasisPointText(row.maximum) + " additional chance.";
	}
	else if(key == "core:mirlanda" && rules.witheringHex)
	{
		const auto & row = *rules.witheringHex;
		result.name = "Withering Hex";
		result.spell = SpellID(SpellID::decode("new-horizons:frailty"));
		result.description = "Frailty removes " + std::to_string(row.at(level))
			+ "% more Creature Defense and also applies at half strength to enemy stacks adjacent to its target. "
			"The extra strip grows by " + std::to_string(row.perLevel) + "% per hero level, capped at "
			+ std::to_string(row.maximum) + "%.";
	}
	else if(key == "core:merist" && rules.hydraKeeper)
	{
		const auto & row = *rules.hydraKeeper;
		result.name = "Hydra Keeper";
		result.creature = CreatureID(CreatureID::decode("core:hydra"));
		result.description = "At the start of each round, Merist's Hydra and Chaos Hydra stacks recover "
			+ fortressBasisPointText(row.at(level)) + " of their starting total HP. This can restore creatures up to their battle-start count. "
			"Starts at " + fortressBasisPointText(row.base) + ", plus " + fortressBasisPointText(row.perLevel)
			+ " per further hero level, capped at " + fortressBasisPointText(row.maximum) + ".";
	}
	else
		return false;
	return true;
}

bool fortressAdventurePresentation(const std::string & key, const FortressSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:voy" && rules.windWitch)
	{
		const auto & row = *rules.windWitch;
		result.name = "Wind Witch";
		result.description = "Voy's creatures gain +" + std::to_string(level >= row.increasedFromLevel ? row.increasedSpeed : row.speed)
			+ " Speed in combat. Starts at +" + std::to_string(row.speed) + ", rising to +" + std::to_string(row.increasedSpeed)
			+ " at hero level " + std::to_string(row.increasedFromLevel) + ". War machines are excluded. Her sea Movement increases by "
			+ std::to_string(row.seaMovementPercent) + "%. She starts with Heavenly Gale.";
	}
	else if(key == "core:verdish" && rules.mending)
	{
		const auto & row = *rules.mending;
		result.name = "Mending";
		result.description = "After a won combat, Verdish restores " + fortressBasisPointText(row.at(level) * 10)
			+ " of each eligible living stack's losses, rounded down per stack. Undead, summoned creatures and war machines are excluded. "
			"The stack must remain in her army or its original slot must still be available. Starts at "
			+ fortressBasisPointText(row.base * 10) + ", plus " + fortressBasisPointText(row.perLevel * 10)
			+ " per further hero level, capped at " + fortressBasisPointText(row.maximum * 10) + ".";
	}
	else if(key == "core:tiva" && rules.diligentStudent)
	{
		const auto & row = *rules.diligentStudent;
		result.name = "Diligent Student";
		result.description = "Each level-up grants Tiva +"
			+ std::to_string(level >= row.increasedFromLevel ? row.increasedKnowledgePerLevel : row.knowledgePerLevel)
			+ " permanent Knowledge in addition to her ordinary growth. Starts at +" + std::to_string(row.knowledgePerLevel)
			+ " per level-up, rising to +" + std::to_string(row.increasedKnowledgePerLevel)
			+ " from hero level " + std::to_string(row.increasedFromLevel) + ".";
	}
	else
		return false;
	return true;
}

bool fortressRetainedPresentation(const CHero & hero, const JsonNode & development, const FortressSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	const auto key = hero.getJsonKey();
	if(key == "core:wystan" && rules.marshSharpshooter)
	{
		if(!resolveOrdinaryCreatureSpecialtyPresentation(hero, development, result))
			return false;
		result.name = "Marsh Sharpshooter";
		result.creature = CreatureID(CreatureID::decode("core:lizardman"));
		result.description = "Lizardmen and Lizard Warriors ignore the long-range penalty and deal "
			+ fortressBasisPointText(*rules.marshSharpshooter * (100 + 3 * (level - 1)))
			+ " more ranged damage. Starts at +10%, growing by 3% of that level-1 bonus per further hero level.";
	}
	else if(key == "core:bron" && rules.levelScaling)
	{
		result.name = "Petrifying Blood";
		result.artwork = detail::identitySpecialtyArtwork(key, "petrifyingBlood");
		result.creature = CreatureID(CreatureID::decode("core:basilisk"));
		result.description = "Once per round per Basilisk or Greater Basilisk stack, the first enemy physical melee hit that "
			"deals damage triggers a petrification attempt on the attacker. The chance gains " + std::to_string(std::min(20, level))
			+ " percentage points above the native chance, growing by 1 per hero level, capped at +20.";
	}
	else if(key == "core:gerwulf" && rules.levelScaling)
	{
		if(!resolveOrdinaryCreatureSpecialtyPresentation(hero, development, result))
			return false;
		result.name = "Trapping Shot";
		result.creature = CreatureID::BALLISTA;
		result.description = "Damaging Ballista hits Cripple the target by -" + std::to_string(std::min(5, 3 + level / 10))
			+ " Speed for three rounds. The penalty starts at -3, reaches -4 at level 10 and -5 at level 20. "
			"Reapplication refreshes one strongest effect. Initiative is unchanged.";
	}
	else
		return false;
	return true;
}
}

bool resolveFortressSpecialtyPresentation(const CHero & hero, const JsonNode & development,
	const CGHeroInstance * captured, SpecialtyPresentation & result)
{
	const auto rules = fortressSpecialtyRules(development);
	const int level = captured ? std::max(1, static_cast<int>(captured->level)) : 1;
	const auto key = hero.getJsonKey();
	if(!fortressCombatPresentation(key, rules, level, result)
		&& !fortressAdventurePresentation(key, rules, level, result)
		&& !fortressRetainedPresentation(hero, development, rules, level, result))
		return false;
	result.summary = result.description;
	return true;
}
}
