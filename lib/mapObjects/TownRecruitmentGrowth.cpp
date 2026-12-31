/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGTownInstance.h"
#include "CGHeroInstance.h"
#include "ElementalNexus.h"
#include "EstatesStewardship.h"
#include "GovernorResearch.h"
#include "GovernorFactionProjects.h"
#include "GovernorLandUse.h"
#include "GovernorProjectExpansion.h"
#include "IOwnableObject.h"
#include "NewHorizonsRecruitmentGrowth.h"
#include "TownSpecialization.h"
#include "../CCreatureHandler.h"
#include "../CPlayerState.h"
#include "../GameLibrary.h"
#include "../StartInfo.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/faction/CTownHandler.h"
#include "../entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../spells/NewHorizonsMagic.h"
#include "../texts/CGeneralTextHandler.h"

int CGTownInstance::creatureGrowth(const int & level) const
{
	return getGrowthInfo(level).totalGrowth();
}

int CGTownInstance::creatureBaseGrowth(CreatureID creature) const
{
	return cb->getCreatureBaseGrowth(creature);
}

int CGTownInstance::creatureHordeGrowth(CreatureID creature) const
{
	const auto * entity = creature.toCreature();
	if(!entity)
		return 0;
	return cb->getCreatureHordeGrowthOverride(creature).value_or(entity->getHorde());
}

int CGTownInstance::creatureBuildingGrowth(BuildingID building, CreatureID creature) const
{
	if(building == BuildingID::SPECIAL_3 && getFactionID() == FactionID::CONFLUX)
		return newHorizonsElementalNexus::prospectiveGrowth(*this, creature);

	if(building != BuildingID::SPECIAL_3
		|| !newHorizonsMagic::rulesActive(cb->getMagicRules())
		|| getFactionID() != FactionID::TOWER)
		return 0;

	const auto mage = CreatureID(CreatureID::decode("core:mage"));
	const auto archMage = CreatureID(CreatureID::decode("core:archMage"));
	return creature == mage || creature == archMage ? 1 : 0;
}

namespace
{
void addSettlementGrowth(GrowthInfo & growth, const CGTownInstance & town, int level, CreatureID creature)
{
	if(const auto * steward = newHorizonsEstates::townSteward(town))
		if(!newHorizonsGovernors::enabled(*town.cb) || newHorizonsGovernors::isServing(town))
			if(const int crypts = newHorizonsHeroes::lordOfTheCryptsGrowth(*steward, town, level))
				growth.entries.emplace_back(crypts, "\n" + LIBRARY->generaltexth->translate("new-horizons.economy.stewardship.lordOfTheCrypts") + " +" + std::to_string(crypts));

	if(const int projectGrowth = newHorizonsGovernors::factionCreatureGrowthBonus(town, creature))
		growth.entries.emplace_back(projectGrowth, "\nGovernor building project +" + std::to_string(projectGrowth));
	if(const int fishery = newHorizonsGovernors::fisheryCreatureGrowth(town, creature))
		growth.entries.emplace_back(fishery, "\nFishery +" + std::to_string(fishery));
	if(const int salted = newHorizonsGovernors::saltedGroundGrowth(town, creature))
		growth.entries.emplace_back(salted, "\nSalted Ground +" + std::to_string(salted));

	if(const auto specialty = newHorizonsTowns::specializationRule(town);
		specialty && specialty->weeklyGrowth > 0 && vstd::contains(town.getTown()->creatures.at(level), specialty->creature))
		growth.entries.emplace_back(specialty->weeklyGrowth, "\n" + newHorizonsTowns::specialization(town)->name + " +" + std::to_string(specialty->weeklyGrowth));
}

/// The strongest growth bonus for this creature among the heroes of the player.
std::shared_ptr<const Bonus> heroCreatureGrowth(const PlayerState & player, CreatureID creature)
{
	std::shared_ptr<const Bonus> result;
	for(const auto * hero : player.getHeroes())
		if(hero && hero->hasBonusOfType(BonusType::CREATURE_WEEKLY_GROWTH))
		{
			const auto rows = hero->getBonuses(Selector::typeSubtype(BonusType::CREATURE_WEEKLY_GROWTH, BonusSubtypeID(creature)));
			for(const auto & row : *rows)
				if(row->val > (result ? result->val : 0))
					result = row;
		}
	return result;
}
}

GrowthInfo CGTownInstance::getGrowthInfo(int level) const
{
	GrowthInfo ret;

	if (level<0 || level >=getTown()->creatures.size())
		return ret;
	if (creatures[level].second.empty())
		return ret; //no dwelling

	const Creature *creature = creatures[level].second.back().toEntity(LIBRARY);
	const int base = creatureBaseGrowth(creature->getId());
	int castleBonus = 0;

	ret.entries.emplace_back(LIBRARY->generaltexth->allTexts[590], base); // \n\nBasic growth %d"

	if (hasBuilt(BuildingID::CASTLE))
		ret.entries.emplace_back(subID, BuildingID::CASTLE, castleBonus = base);
	else if (hasBuilt(BuildingID::CITADEL))
		ret.entries.emplace_back(subID, BuildingID::CITADEL, castleBonus = base / 2);

	if(getTown()->hordeLvl.at(0) == level)//horde 1
		if(hasBuilt(BuildingID::HORDE_1))
			ret.entries.emplace_back(subID, BuildingID::HORDE_1, creatureHordeGrowth(creature->getId()));

	if(getTown()->hordeLvl.at(1) == level)//horde 2
		if(hasBuilt(BuildingID::HORDE_2))
			ret.entries.emplace_back(subID, BuildingID::HORDE_2, creatureHordeGrowth(creature->getId()));

	//statue-of-legion-like bonus: % to base+castle
	TConstBonusListPtr bonuses2 = getBonusesOfType(BonusType::CREATURE_GROWTH_PERCENT);
	for(const auto & b : *bonuses2)
	{
		const auto growth = b->val * (base + castleBonus) / 100;
		if (growth)
		{
			ret.entries.emplace_back(growth, b->Description(cb, growth));
		}
	}

	//other *-of-legion-like bonuses (%d to growth cumulative with grail)
	// Note: bonus uses 1-based levels (Pikeman is level 1), town list uses 0-based (Pikeman in 0-th creatures entry)
	TConstBonusListPtr bonuses = getBonusesOfType(BonusType::CREATURE_GROWTH, BonusCustomSubtype::creatureLevel(level+1));
	for(const auto & b : *bonuses)
		ret.entries.emplace_back(b->val, b->Description(cb));

	// New Horizons' Tower Library contribution is intentionally narrower than
	// the legacy library bonus and is shared with prospective AI valuation.
	// Conflux's Elemental Nexus uses the same slot with its current growth mode.
	if(hasBuilt(BuildingID::SPECIAL_3))
	{
		const auto libraryGrowth = creatureBuildingGrowth(BuildingID::SPECIAL_3, creature->getId());
		if(libraryGrowth > 0)
			ret.entries.emplace_back(subID, BuildingID::SPECIAL_3, libraryGrowth);
	}

	int dwellingBonus = 0;
	if(const PlayerState *p = cb->getPlayerState(tempOwner, false))
	{
		dwellingBonus = getDwellingBonus(creatures[level].second, p->getOwnedObjects());
	}
	if(dwellingBonus)
		ret.entries.emplace_back(LIBRARY->generaltexth->allTexts[591], dwellingBonus); // \nExternal dwellings %+d

	addSettlementGrowth(ret, *this, level, creature->getId());

	if(const auto * player = tempOwner.isValidPlayer() ? cb->getPlayerState(tempOwner, false) : nullptr)
		if(const auto bonus = heroCreatureGrowth(*player, creature->getId()))
			if(const int added = (ret.totalGrowth() * bonus->val + 99) / 100) // Up, or the final scale of all growth would swallow it.
				ret.entries.emplace_back(added, "\n" + bonus->description.toString(LIBRARY->generaltexth.get()) + " +" + std::to_string(added));

	if(hasBuilt(BuildingID::GRAIL)) //grail - +50% to ALL (so far added) growth
		ret.entries.emplace_back(subID, BuildingID::GRAIL, ret.totalGrowth() / 2);

	// Compute the Grail from the raw subtotal before applying either player handicap or recruitment scaling.
	if(tempOwner.isValidPlayer())
	{
		auto * playerSettings = cb->getPlayerSettings(tempOwner);
		ret.handicapPercentage = playerSettings->handicap.percentGrowth;
	}
	else
		ret.handicapPercentage = 100;

	ret.recruitmentGrowthPercentage = newHorizonsRecruitmentGrowth::percentage(cb->getSettings());
	return ret;
}

int CGTownInstance::getDwellingBonus(const std::vector<CreatureID>& creatureIds, const std::vector<const CGObjectInstance * >& dwellings) const
{
	int totalBonus = 0;
	for (const auto& dwelling : dwellings)
	{
		const auto & dwellingCreatures = dwelling->asOwnable()->providedCreatures();
		bool hasMatch = false;
		for (const auto& creature : dwellingCreatures)
			hasMatch |= vstd::contains(creatureIds, creature);

		if (hasMatch)
			totalBonus += 1;
	}
	return totalBonus;
}
