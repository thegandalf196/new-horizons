/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "processors/TurnOrderProcessor.h"
#include "../lib/CPlayerState.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/EstatesStewardship.h"
#include "../lib/mapObjects/GovernorProjects.h"
#include "../lib/mapObjects/GovernorLandUse.h"
#include "../lib/mapping/CMap.h"
#include "../lib/networkPacks/GovernorProjectPacks.h"

bool CGameHandler::commissionGovernorProject(ObjectInstanceID townId, newHorizonsGovernors::ProjectType type,
	ObjectInstanceID targetId, SpellID spell, PlayerColor player, const std::vector<int3> & targetTiles, newHorizonsGovernors::ProjectFocus focus)
{
	const auto reject = [this](const char * reason)
	{
		complain(reason);
		return false;
	};
	const auto * town = gameInfo().getTown(townId);
	if(!town || !player.isValidPlayer() || town->getOwner() != player)
		return reject("Only an owned town may commission a Governor project");
	if(!newHorizonsGovernors::projectsEnabled(gameInfo()) || !turnOrder->isPlayerMakingTurn(player))
		return reject("Governor projects require an enabled game and the owner's active turn");
	if(!newHorizonsEstates::townSteward(*town))
		return reject("Appoint a Governor before commissioning a project");
	const auto & map = gameState().getMap();
	if(!map.governorProject(townId).empty() || town->governorResearch.activeSpell.hasValue())
		return reject("This town already has an unfinished project");
	auto selectedTiles = targetTiles;
	if(selectedTiles.empty() && (type == newHorizonsGovernors::ProjectType::SALT_THE_EARTH
		|| type == newHorizonsGovernors::ProjectType::LAND_RECLAMATION))
		selectedTiles = newHorizonsGovernors::automaticGovernorLandTiles(*town, type);
	const auto quote = newHorizonsGovernors::projectQuote(*town, type, targetId, spell, selectedTiles, focus);
	if(!quote)
		return reject("This project has no eligible target or upgrade");
	const auto * state = gameInfo().getPlayerState(player);
	if(!state || !state->resources.canAfford(quote->cost))
		return reject("The kingdom cannot afford this project");
	GovernorProjectChanged update;
	update.town = townId;
	update.owner = player;
	update.before = map.governorProject(townId);
	update.after.type = type;
	update.after.target = targetId;
	update.after.spell = spell;
	update.after.targetTiles = std::move(selectedTiles);
	update.after.focus = focus;
	update.after.owner = player;
	update.after.targetLevel = quote->targetLevel;
	update.after.requiredWork = quote->requiredWork;
	update.after.paidCost = quote->cost;
	update.cost = quote->cost;
	update.serviceDayBefore = update.serviceDayAfter = map.governorLastServiceDay(townId);
	sendAndApply(update);
	logGlobal->info("Governor project commissioned day=%d player=%d type=%d town=%d target=%d",
		gameInfo().getCalendar().getCurrentDay(), player.getNum(), static_cast<int>(type), townId.getNum(), targetId.getNum());
	return true;
}
