/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSpecialtyArtwork.h"
#include "NewHorizonsStrongholdExtendedPresentation.h"
#include "NewHorizonsStrongholdSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsRevisedSpecialties.h"
#include "NewHorizonsOrdinaryCreatureSpecialties.h"
#include "CHero.h"
#include "../../mapObjects/CGHeroInstance.h"

namespace newHorizonsHeroes
{
namespace
{
std::string strongholdBasisPointText(int value)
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

bool strongholdCombatPresentation(const std::string & key, const StrongholdSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:cragHack" && rules.battleHungry)
	{
		const auto & row = *rules.battleHungry;
		result.name = "Battle Hungry";
		result.description = "Crag Hack's army begins each combat with "
			+ std::to_string(std::min(row.maximumCharges, row.charges + level / row.levelsPerAdditionalCharge))
			+ " Bloodrage charges already earned, within the ordinary Bloodrage cap. Starts at " + std::to_string(row.charges)
			+ ", plus 1 per " + std::to_string(row.levelsPerAdditionalCharge) + " hero levels, capped at "
			+ std::to_string(row.maximumCharges) + ". These charges do not count as destroyed stacks for other effects.";
	}
	else if(key == "core:dessa" && rules.vendetta)
	{
		const auto & row = *rules.vendetta;
		result.name = "Vendetta";
		result.description = "When an enemy stack kills creatures in Dessa's army, her whole army deals "
			+ std::to_string(row.at(level)) + "% extra damage to that stack for the rest of the combat. Starts at "
			+ std::to_string(row.base) + "%, plus " + std::to_string(row.perLevel)
			+ " percentage point per further hero level, capped at " + std::to_string(row.maximum) + "%.";
	}
	else if(key == "core:terek" && rules.strongman && rules.strongman->primaryPointsPerBonus > 0)
	{
		const auto divisor = std::to_string(rules.strongman->primaryPointsPerBonus);
		result.name = "Mens Sana in Corpore Sano";
		result.artwork = "newHorizons/heroSpecialties/TerekMensSanaInCorporeSano";
		result.description = "Terek gains +1 Spell Power for every " + divisor + " Attack and +1 Knowledge for every " + divisor + " Defense.";
	}
	else if(key == "core:terek" && rules.strongman)
	{
		const auto & row = *rules.strongman;
		result.name = "Strongman";
		result.creature = CreatureID(CreatureID::decode("core:behemoth"));
		result.description = "Behemoths and Ancient Behemoths deal +"
			+ strongholdBasisPointText(row.basePercent * (100 + (level - 1) * row.percentOfBasePerLevel))
			+ " physical damage. Starts at +" + std::to_string(row.basePercent)
			+ "%, increasing by " + std::to_string(row.percentOfBasePerLevel) + "% of that level-1 bonus per further hero level.";
	}
	else
		return false;
	return true;
}

bool strongholdAdventurePresentation(const std::string & key, const StrongholdSpecialtyRules & rules,
	int level, SpecialtyPresentation & result)
{
	if(key == "core:gundula" && rules.victorsMomentum)
	{
		const auto & row = *rules.victorsMomentum;
		result.name = "Victor's Momentum";
		result.description = "After a won combat, Gundula's army gains +" + strongholdBasisPointText(row.at(level) * 10)
			+ " damage in its next combat. A new win refreshes the bonus, which does not stack. Losing or retreating loses it. "
			"Starts at +" + strongholdBasisPointText(row.base * 10) + ", plus " + strongholdBasisPointText(row.perLevel * 10)
			+ " per further hero level, capped at +" + strongholdBasisPointText(row.maximum * 10) + ".";
	}
	else if(key == "core:saurug" && rules.spoilsOfRage)
	{
		const auto & row = *rules.spoilsOfRage;
		result.name = "Spoils of Rage";
		result.description = "After a won combat, Saurug gains 1 Gem per enemy stack his army destroyed, up to "
			+ std::to_string(row.maximumGems + level / row.levelsPerAdditionalGem) + " Gems per combat. Starts at "
			+ std::to_string(row.maximumGems) + ", plus 1 per " + std::to_string(row.levelsPerAdditionalGem)
			+ " hero levels. Summoned and fleeing stacks do not count.";
	}
	else if(key == "core:oris" && rules.spiritTeacher)
	{
		const auto & row = *rules.spiritTeacher;
		result.name = "Spirit Teacher";
		result.artwork = detail::identitySpecialtyArtwork(key, "spiritTeacher");
		result.description = "Mentor's experience award to other heroes increases by " + strongholdBasisPointText(row.at(level) * 10)
			+ ". Starts at " + strongholdBasisPointText(row.base * 10) + ", plus " + strongholdBasisPointText(row.perLevel * 10)
			+ " per further hero level, capped at " + strongholdBasisPointText(row.maximum * 10)
			+ ". The ordinary Mentor eligibility and weekly limit apply.";
	}
	else
		return false;
	return true;
}

bool strongholdRetainedPresentation(const CHero & hero, const JsonNode & development,
	int level, SpecialtyPresentation & result)
{
	const auto scaling = specialtyLevelScaling(development);
	if(!scaling)
		return false;
	const auto key = hero.getJsonKey();
	if((key == "core:krellion" || key == "core:vey" || key == "core:jabarkas")
		&& (!strongholdLevelScalingEnabled(development, key)
			|| !resolveOrdinaryCreatureSpecialtyPresentation(hero, development, result)))
		return false;
	if(key == "core:krellion")
	{
		result.name = "Prizefighter's Roar";
		result.creature = CreatureID(CreatureID::decode("core:ogre"));
		result.description = "Each accepted Ogre or Ogre Magus primary strike, including ordinary retaliation, casts "
			+ std::string(level >= 10 ? "Expert" : "Advanced")
			+ " Bloodlust on a random legal friendly stack. Bloodlust reaches Expert mastery at hero level 10.";
	}
	else if(key == "core:vey")
	{
		result.name = "Archshaman";
		result.creature = CreatureID(CreatureID::decode("core:ogreMage"));
		result.description = "Ogre Magi cast Berserk and Misfortune at Advanced mastery with "
			+ std::to_string(3 + level / 10) + " shared charges. Starts at 3 charges, plus 1 per ten hero levels. "
			"Ordinary Ogres gain neither spell.";
	}
	else if(key == "core:jabarkas")
	{
		const int attack = levelScaledOrdinaryValue(*scaling, "furyOfTheHordeAttack", 2, level);
		const int defense = levelScaledOrdinaryValue(*scaling, "furyOfTheHordeDefense", 2, level);
		const int damage = levelScaledOrdinaryValue(*scaling, "furyOfTheHordeDamage", 1, level);
		result.name = "Fury of the Horde";
		result.creature = CreatureID(CreatureID::decode("core:orc"));
		result.description = "Orcs and Orc Chieftains become melee fighters with +" + std::to_string(attack)
			+ " Attack, +" + std::to_string(defense) + " Defense and +" + std::to_string(damage)
			+ " minimum and maximum damage. These bonuses grow by " + std::to_string(scaling->percentOfBasePerLevel)
			+ "% of their level-1 values per further level. Orc Rage adds primary melee damage equal to their own casualty "
			"percentage from battle-start native count. Wounds do not count and restoration lowers that deficit.";
	}
	else if(key == "core:zubin" && development["revisedSpecialties"].Struct().contains("fireballPower"))
	{
		const auto & row = development["revisedSpecialties"]["fireballPower"];
		const int current = static_cast<int>(std::min<int64_t>(row["maximumPowerPermille"].Integer(), row["powerPermille"].Integer()
			+ (level - 1) * row["powerPermillePerLevel"].Integer()));
		result.name = "Fireball";
		result.spell = SpellID::FIREBALL;
		result.description = "Fireball gains " + strongholdBasisPointText(current * 10)
			+ " more Spell Power damage. Starts at +15%, plus 1.5 percentage points per further hero level, capped at +45%.";
	}
	else
		return false;
	return true;
}
}

bool resolveStrongholdExtendedPresentation(const CHero & hero, const JsonNode & development,
	const CGHeroInstance * captured, SpecialtyPresentation & result)
{
	const auto rules = strongholdSpecialtyRules(development);
	const int level = captured ? std::max(1, static_cast<int>(captured->level)) : 1;
	const auto key = hero.getJsonKey();
	if(!strongholdCombatPresentation(key, rules, level, result)
		&& !strongholdAdventurePresentation(key, rules, level, result)
		&& !strongholdRetainedPresentation(hero, development, level, result))
		return false;
	result.summary = result.description;
	return true;
}
}
