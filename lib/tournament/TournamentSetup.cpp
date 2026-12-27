/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Tournament.h"

#include "../CPlayerState.h"
#include "../StartInfo.h"
#include "../gameState/EVictoryLossCheckResult.h"
#include "../gameState/CGameState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapping/CMap.h"
#include "../texts/MetaString.h"

#include <vstd/RNG.h>

#include <algorithm>
#include <stdexcept>

namespace
{
/// The player's seat, or the first one when only the computer plays.
PlayerColor firstSide(const StartInfo & start)
{
	const auto human = std::ranges::find_if(start.playerInfos, [](const auto & seat) { return seat.second.isControlledByHuman(); });
	return human != start.playerInfos.end() ? human->first : start.playerInfos.begin()->first;
}

PlayerColor secondSide(const StartInfo & start, PlayerColor first, const std::optional<PlayerColor> & chosen)
{
	if(chosen && *chosen != first && start.playerInfos.contains(*chosen))
		return *chosen;
	return std::ranges::find_if(start.playerInfos, [first](const auto & seat) { return seat.first != first; })->first;
}

/// The hero that stays when a side has several: the one shown in the lobby, else the most experienced.
ObjectInstanceID leadingHero(const std::vector<CGHeroInstance *> & heroes, HeroTypeID shown)
{
	const auto experience = [](const CGHeroInstance * hero)
	{
		return hero->exp == CGHeroInstance::UNINITIALIZED_EXPERIENCE ? TExpType(0) : hero->exp;
	};
	const auto lobbyHero = std::ranges::find_if(heroes, [shown](const auto * hero) { return shown.isValid() && hero->getHeroTypeID() == shown; });
	if(lobbyHero != heroes.end())
		return (*lobbyHero)->id;
	return (*std::ranges::max_element(heroes, {}, experience))->id;
}
}

void CGameState::admitTournamentRequest()
{
	auto & options = scenarioOps->extraOptionsInfo;
	if(scenarioOps->mode != EStartMode::NEW_GAME)
		options.tournament.reset();
	if(!options.tournament)
		return;
	options.tournament->validate();
	// The one hero of a side has no town to govern.
	options.governors = false;
}

void CGameState::openTournament()
{
	const auto & request = scenarioOps->extraOptionsInfo.tournament;
	logGlobal->info("Tournament: %s", request ? "on" : "off");
	if(!request)
		return;
	auto & seats = scenarioOps->playerInfos;
	if(seats.size() < 2 || map->battleOnly)
		throw std::runtime_error("A tournament needs a map with at least two players");

	const auto first = firstSide(*scenarioOps);
	const auto second = secondSide(*scenarioOps, first, request->rival);
	tournamentMatch.emplace(first, second, request->days);

	std::erase_if(seats, [this](const auto & seat) { return !tournamentMatch->isSide(seat.first); });
	// Heroes of a closed seat leave with all they carry. Its towns, mines and dwellings turn neutral.
	for(auto * object : map->getObjects())
	{
		auto * town = dynamic_cast<CGTownInstance *>(object);
		if(town && town->alignmentToPlayer.isValidPlayer() && !tournamentMatch->isSide(town->alignmentToPlayer))
			town->alignmentToPlayer = PlayerColor::NEUTRAL;
		if(!object->getOwner().isValidPlayer() || tournamentMatch->isSide(object->getOwner()))
			continue;
		if(object->ID == Obj::HERO || object->ID == Obj::RANDOM_HERO || object->ID == Obj::HERO_PLACEHOLDER)
			map->eraseObject(object->id);
		else
			object->tempOwner = PlayerColor::NEUTRAL;
	}
	// Allies of the map are rivals here.
	auto & firstTeam = map->players[first.getNum()].team;
	auto & secondTeam = map->players[second.getNum()].team;
	if(firstTeam == secondTeam)
	{
		firstTeam = TeamID(first.getNum());
		secondTeam = TeamID(second.getNum());
	}
}

void CGameState::keepOneHeroPerTournamentSide(vstd::RNG & randomGenerator)
{
	if(!tournamentMatch)
		return;
	for(const auto & side : tournamentMatch->getSides())
	{
		auto & seat = scenarioOps->playerInfos.at(side);
		std::vector<CGHeroInstance *> heroes;
		for(auto * hero : map->getObjects<CGHeroInstance>())
			if(hero->ID == Obj::HERO && hero->getOwner() == side)
				heroes.push_back(hero);
		if(!heroes.empty())
		{
			const auto kept = leadingHero(heroes, seat.hero);
			for(const auto * hero : heroes)
				if(hero->id != kept)
					map->eraseObject(hero->id);
			continue;
		}
		const auto towns = map->getObjects<CGTownInstance>();
		const auto town = std::ranges::find_if(towns, [side](const auto * candidate) { return candidate->getOwner() == side; });
		if(town == towns.end())
			throw std::runtime_error("A tournament side has neither a hero nor a town on this map");
		// Without a hero this side could not fight.
		const auto heroType = pickNextHeroType(randomGenerator, side);
		seat.hero = heroType;
		placeStartingHero(side, heroType, (*town)->anchorPos());
	}
}

std::optional<EVictoryLossCheckResult> CGameState::checkTournamentOutcome(PlayerColor player) const
{
	if(!tournamentMatch || !tournamentMatch->isSide(player))
		return std::nullopt;
	const auto text = [](const std::string & id) { return MetaString::createFromTextID("vcmi.tournament.match." + id); };
	const auto lost = [&text](const std::string & reason) { return EVictoryLossCheckResult::defeat(text(reason), text("rivalLost")); };
	const auto won = EVictoryLossCheckResult::victory(text("won"), text("rivalWon"));

	if(const auto winner = tournamentMatch->winner())
		return *winner == player ? won : lost("lost");
	// Whatever else the map asks for, the last side standing wins.
	if(getPlayerState(tournamentMatch->rivalOf(player))->status == EPlayerStatus::LOSER)
		return won;
	const auto * state = getPlayerState(player);
	if(state->getHeroes().empty())
		return lost("heroLost");
	const auto hadTown = [this, player]()
	{
		return std::ranges::any_of(map->getAllTowns(), [this, player](const auto & town) { return hasEverControlled(player, town); });
	};
	if(state->getTowns().empty() && hadTown())
		return lost("townLost");
	return std::nullopt;
}
