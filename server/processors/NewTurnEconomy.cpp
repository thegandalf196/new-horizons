/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "NewTurnProcessor.h"
#include "../CGameHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownSpecialization.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapObjects/NewHorizonsEstates.h"
#include "../../lib/mapObjects/NewHorizonsEstatesPolicy.h"
#include "../../lib/mapObjects/GovernorFactionProjects.h"
#include "../../lib/mapObjects/GovernorFactionFocus.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/callback/IGameRandomizer.h"
#include <vstd/RNG.h>

namespace
{
void addWeeklyTownIncome(CGameHandler & gameHandler, const PlayerState & state, const CGTownInstance & town,
	bool usesNewHorizonsEconomy, ResourceSet & income,
	std::map<ObjectInstanceID, std::vector<GameResID>> & mysticPondResults)
{
	if(town.hasBuilt(BuildingSubID::TREASURY))
	{
		// Legacy Treasury interest is intentionally unchanged. New Horizons
		// applies its cap per physical Treasury, using the balance at week start.
		const int treasuryIncome = usesNewHorizonsEconomy
			? newHorizonsEconomy::treasuryWeeklyIncome(state.resources[EGameResID::GOLD])
			: state.resources[EGameResID::GOLD] / 10;
		income[EGameResID::GOLD] += treasuryIncome;
	}

	if(const auto specialty = newHorizonsTowns::specializationRule(town);
		specialty && specialty->activeWeeklyResource() > 0 && specialty->resource.hasValue())
		income[specialty->resource] += specialty->activeWeeklyResource();

	if(!town.hasBuilt(BuildingSubID::MYSTIC_POND))
		return;

	static constexpr std::array rareResources = {
		GameResID::MERCURY,
		GameResID::SULFUR,
		GameResID::CRYSTAL,
		GameResID::GEMS
	};

	if(usesNewHorizonsEconomy)
	{
		auto & result = mysticPondResults[town.id];
		result.clear();
		const int picks = newHorizonsGovernors::factionMysticPondPicks(town);
		const auto directed = newHorizonsGovernors::factionMysticPondDirectedResource(town);
		result.reserve(picks);
		for(int pick = 0; pick < picks; ++pick)
		{
			const auto random = *RandomGeneratorUtil::nextItem(rareResources, gameHandler.getRandomGenerator());
			const auto resID = pick == 0 && directed != GameResID::NONE ? directed : random;
			result.push_back(resID);
			income[resID] += 1;
		}
	}
	else
	{
		auto resID = *RandomGeneratorUtil::nextItem(rareResources, gameHandler.getRandomGenerator());
		int resVal = gameHandler.getRandomGenerator().nextInt(1, 4);
		income[resID] += resVal;

		gameHandler.setObjPropertyValue(town.id, ObjProperty::BONUS_VALUE_FIRST, resID);
		gameHandler.setObjPropertyValue(town.id, ObjProperty::BONUS_VALUE_SECOND, resVal);
	}
}
}

ResourceSet NewTurnProcessor::generatePlayerIncome(PlayerColor playerID, bool newWeek,
	std::map<ObjectInstanceID, std::vector<GameResID>> & mysticPondResults)
{
	const PlayerState & state = gameHandler->gameState().players.at(playerID);
	ResourceSet income;
	const bool usesNewHorizonsEconomy = newHorizonsMagic::rulesActive(gameHandler->gameState().getMagicRules());

	if(newWeek)
	{
		for(const auto & town : state.getTowns())
			addWeeklyTownIncome(*gameHandler, state, *town, usesNewHorizonsEconomy, income, mysticPondResults);

		bool hasCrystalGenCreature = false;
		for(const auto & hero : state.getHeroes())
			for(const auto & stack : hero->stacks)
				if(stack.second->hasBonusOfType(BonusType::SPECIAL_CRYSTAL_GENERATION))
					hasCrystalGenCreature = true;

		for(const auto & town : state.getTowns())
			for(const auto & stack : town->stacks)
				if(stack.second->hasBonusOfType(BonusType::SPECIAL_CRYSTAL_GENERATION))
					hasCrystalGenCreature = true;

		if(hasCrystalGenCreature)
			income[EGameResID::CRYSTAL] += 3;

		income += newHorizonsEstates::weeklyAlchemistIncome(state);
	}
	return state.dailyResourceIncome(income);
}


void NewTurnProcessor::grantWeeklyMineDefenders(int32_t week)
{
	std::map<PlayerColor, std::pair<int32_t, int32_t>> amounts;
	for(const auto & [player, state] : gameHandler->gameState().players)
		amounts[player] = {newHorizonsEstates::mercenaryWeeklyCount(state), newHorizonsEstates::companyDefenseLevel(state)};
	for(const auto * mine : gameHandler->gameState().getMap().getObjects<CGMine>())
	{
		if(!mine->getOwner().isValidPlayer() || !amounts.contains(mine->getOwner()))
			continue;
		const auto [legacy, defensiveLevel] = amounts.at(mine->getOwner());
		mine->grantWeeklyMercenaries(*gameHandler, week, legacy);
		if(defensiveLevel > 0)
			mine->grantWeeklyCompanyDefenders(*gameHandler, week, defensiveLevel);
	}
}
