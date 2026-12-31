/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ElementalAttunementHistoricalRules.h"
#include "../lib/GameSettings.h"
#include "../lib/json/JsonNode.h"
#include "../lib/mapping/CMap.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/bonuses/BonusSelector.h"

namespace testReleasedCaptures
{
/// Installs the hero and perk rules every released save captured before format 1197,
/// without the reinforced machines and Sylvan Tactics 6 of format 1205:
/// Estates policy 2 (core stewards), Clavius's Lord of the Crypts and Elemental Attunement policy 1.
/// Tests that write a fresh match at an older format use this, since newer captures refuse older writers.
inline void useReleasedEstatesAndSpecialties(CMap & map)
{
	JsonNode heroes = elementalAttunementHistoricalHeroes();
	heroes["revisedSpecialties"].Struct().erase("graveProfiteer");
	heroes["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 1;
	// Before format 1212 Fortress had Bulwark of the Mire and Shroud of Nighon had Vanish.
	auto & bron = heroes["startingSkills"]["startingPerkProfiles"]["core:bron"].Vector().front();
	bron["perk"].String() = "new-horizons:bulwarkOfTheMire.thickHide";
	auto & broghild = heroes["startingSkills"]["startingPerkProfiles"]["core:broghild"].Vector().front();
	broghild["perk"].String() = "new-horizons:bulwarkOfTheMire.toxicSpines";
	heroes.setOverrideFlag(true);
	JsonNode perks = elementalAttunementHistoricalRules();
	perks["estatesPolicyVersion"].Integer() = 2;
	// Reinforced machines and Fleetfoot after Wait came with format 1205.
	perks.Struct().erase("supportMachinePolicy");
	// Handling of Hazardous Beasts and its marker came with format 1212.
	perks.Struct().erase("hazardousBeastsPolicy");
	const JsonNode released1211(JsonPath::builtin("test/newHorizonsBulwarkOfTheMire1211"));
	for(const char * skill : {"new-horizons:bulwarkOfTheMire", "new-horizons:shroudOfMalassa"})
		perks["skills"][skill] = released1211[skill];
	if(perks.Struct().contains("sylvanTacticsPolicy"))
		perks["sylvanTacticsPolicy"].Integer() = 5;
	perks.setOverrideFlag(true);
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perks));
	JsonNode emptySpecs(JsonMap{});
	emptySpecs.setOverrideFlag(true);
	map.overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, std::move(emptySpecs));
}

/// Handling of Hazardous Beasts rank grants and Merist's early Immortal Flesh came with format
/// 1212, and the Skill's ranks are library data no map can override. A test that writes a fresh
/// match at an older format first removes them from every hero, as no released match had them.
/// The second hit of the perk Twin Arrow, with which Astral begins, is newer still.
inline void dropHazardousBeastsBonuses(CMap & map)
{
	const auto drop = [](CGHeroInstance * hero)
	{
		if(hero)
			hero->removeBonuses(Selector::type()(BonusType::BEAST_ABILITY)
				.Or(Selector::type()(BonusType::IGNORES_OPPORTUNITY_ATTACKS))
				.Or(Selector::type()(BonusType::SPELL_SECOND_TARGET)));
	};
	for(const auto & object : map.objects)
		drop(dynamic_cast<CGHeroInstance *>(object.get()));
	for(const auto identity : map.getHeroesInPool())
		drop(map.tryGetFromHeroPool(identity));
}
}
