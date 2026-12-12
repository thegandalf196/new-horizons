/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HorizonsAI.h"
#include "Governance.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/ScopeGuard.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/networkPacks/PacksForClient.h"

namespace
{
// requestSent is emitted synchronously on the submitting thread. A battle
// worker sharing the callback must never register its commands as field moves.
thread_local HorizonsAI * submittingAdventure = nullptr;
}

void HorizonsAI::initGameInterface(std::shared_ptr<Environment> environment, std::shared_ptr<CCallback> callback)
{
	env = std::move(environment);
	cb = std::move(callback);
	cbc = cb;
	playerID = *cb->getPlayerID();
}

std::string HorizonsAI::getBattleAIName() const
{
	const auto & name = settings["ai"]["combatEnemyAI"];
	return name.getType() == JsonNode::JsonType::DATA_STRING ? name.String() : "HorizonsBattleAI";
}

void HorizonsAI::yourTurn(QueryID id)
{
	playing = true;
	ending = false;
	actions = 0;
	skipGovernors = false;
	resting.clear();
	townAttempts.clear();
	for(auto & [hero, campaign] : campaigns)
	{
		campaign.exhausted.clear();
		campaign.crossed.clear();
	}
	reply(id, 0);
	if(pending.empty())
		advance();
}

void HorizonsAI::requestSent(const CPackForServer *, int id)
{
	if(submittingAdventure == this)
		pending.insert(id);
}

void HorizonsAI::requestRealized(PackageApplied * receipt)
{
	if(receipt->player != playerID || !pending.erase(receipt->requestID))
		return;
	if(governanceReceipt && *governanceReceipt == static_cast<int>(receipt->requestID))
	{
		skipGovernors = !receipt->result;
		governanceReceipt.reset();
	}
	if(ending && !receipt->result)
		ending = false;
	advance();
}

void HorizonsAI::playerBlocked(int reason, bool start)
{
	if(reason == PlayerBlocked::ONGOING_MOVEMENT)
		inMovement = start;
	if(reason == PlayerBlocked::UPCOMING_BATTLE && start)
		inCombat = true;
	if(!start)
		advance();
}

void HorizonsAI::battleEnded()
{
	inCombat = false;
	advance();
}

void HorizonsAI::battleEnd(const BattleID & battle, const BattleResult * result, QueryID id)
{
	CAdventureAI::battleEnd(battle,result,id);
	if(id != QueryID::NONE && cb->getPlayerState(playerID)->isHuman())
		reply(id,0);
}

void HorizonsAI::playerEndsTurn(PlayerColor player)
{
	if(player == playerID)
		playing = false;
}

void HorizonsAI::finish() { playing = false; }

void HorizonsAI::heroMoved(const TryMoveHero & move, bool)
{
	if(!playing || move.id != movingHero || !route || move.start == move.end) return;
	const auto * hero = cb->getHero(move.id);
	if(!hero || hero->getOwner() != playerID || hero->pos != move.end) return;
	// The client already applied this step. A blocked visit leaves the hero
	// at its origin; a portal can land outside the submitted walking path.
	const auto from = hero->convertToVisitablePos(move.start);
	const auto to = hero->visitablePos();
	campaigns[move.id].crossed.emplace(from,to);
	logAi->debug("HorizonsAI traversed player %s day %d hero %d from %s to %s",
		playerID.toString(),cb->getCalendar().getCurrentDay(),move.id.getNum(),from.toString(),to.toString());
}

void HorizonsAI::reconcileMove()
{
	if(!route)
		return;
	auto & campaign = campaigns[movingHero];
	const auto heroes = cb->getHeroesInfo();
	const auto moving = std::ranges::find(heroes,movingHero,&CGHeroInstance::id);
	if(moving != heroes.end())
	{
		const auto here = (*moving)->visitablePos();
		if(here == origin || here == route->objective.tile)
			campaign.exhausted.insert(route->objective);
	}
	route.reset();
}

void HorizonsAI::advance()
{
	if(!playing || submitting || ending || inMovement || inCombat || !pending.empty())
		return;
	submitting = true;
	submittingAdventure = this;
	const auto reset = vstd::makeScopeGuard([&](){ submittingAdventure = nullptr; submitting = false; });
	reconcileMove();
	if(cb->getPlayerStatus(playerID) != EPlayerStatus::INGAME)
	{
		playing = false;
		return;
	}
	if(++actions <= 256)
	{
		if(horizons::developTowns(*cb, townAttempts))
			return;
		if(!skipGovernors)
		{
			governanceReceipt = horizons::administerGovernors(*cb);
			if(governanceReceipt) return;
			skipGovernors = true;
		}
		const auto heroes = cb->getHeroesInfo();
		const auto governorAtHome = [](const CGHeroInstance * hero)
		{
			return hero->getVisitedTown() && newHorizonsEstates::stewardedTown(*hero) == hero->getVisitedTown();
		};
		double fieldStrength = 0;
		for(const auto * hero : heroes)
			if(!hero->isGarrisoned() && !governorAtHome(hero))
				fieldStrength = std::max(fieldStrength,static_cast<double>(hero->getTotalStrength()));
		// A spare governor may accumulate several weeks of recruits. Keep a
		// comparable field army in charge, but let a substantially stronger
		// reserve lead a campaign while its former commander can handle raids.
		const auto reserve = std::ranges::max_element(heroes,{},&CGHeroInstance::getTotalStrength);
		for(const auto * hero : heroes)
		{
			const bool mobilize = hero == *reserve && hero->getTotalStrength() > 1.5 * fieldStrength;
			if(hero->isGarrisoned())
			{
				const auto * town = hero->getVisitedTown();
				if(mobilize && town && townAttempts.emplace(town->id,-4).second)
				{
					cb->swapGarrisonHero(town);
					return;
				}
				continue;
			}
			if(hero->movementPointsRemaining() <= 0 || resting.contains(hero->id) || (governorAtHome(hero) && !mobilize)) continue;
			auto & campaign = campaigns[hero->id];
			route = horizons::planAdventure(*cb, *hero, campaign);
			if(!route)
			{
				resting.insert(hero->id);
				continue;
			}
			campaign.objective = route->objective;
			origin = hero->visitablePos();
			movingHero = hero->id;
			std::vector<int3> path;
			for(const auto & tile : route->steps)
				path.push_back(hero->convertFromVisitablePos(tile));
			logAi->debug("HorizonsAI hero %d objective %d at %s, utility %f estimated loss %llu",
				hero->id.getNum(), route->objective.object.getNum(), route->objective.tile.toString(), route->utility, route->loss);
			if(route->spell != SpellID::NONE)
				cb->castSpell(hero,route->spell,route->steps.front());
			else if(route->activateTeleport)
				cb->moveHero(hero,hero->pos,false,route->layer);
			else
				cb->moveHero(hero, path, route->layer == EPathfindingLayer::AIR || route->layer == EPathfindingLayer::WATER, route->layer);
			return;
		}
	}
	ending = true;
	cb->endTurn();
}
