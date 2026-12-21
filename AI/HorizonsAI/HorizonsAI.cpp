/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HorizonsAI.h"
#include "KingdomReport.h"
#include "Reinforcements.h"
#include "Governance.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/ScopeGuard.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/pathfinder/NewHorizonsTravelSafety.h"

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
	return "HorizonsBattleAI";
}

void HorizonsAI::yourTurn(QueryID id)
{
	playing = true;
	ending = false;
	actions = 0;
	rejectedCommands = rejectedEndTurns = landings = 0;
	endTurnReceipt.reset();
	fieldReceipt.reset();
	skipGovernors = false;
	resting.clear();
	pooled.clear();
	pooling = false;
	townAttempts.clear();
	for(auto & [hero, campaign] : campaigns)
	{
		campaign.exhausted.clear();
		campaign.crossed.clear();
	}
	horizons::reportKingdom(*cb, "start");
	reply(id, 0);
	if(pending.empty())
		advance();
}

void HorizonsAI::requestSent(const CPackForServer *, int id)
{
	if(submittingAdventure != this)
		return;
	pending.insert(id);
	if(!sent)
		sent = id;
}

void HorizonsAI::requestRealized(PackageApplied * receipt)
{
	if(receipt->player != playerID)
		return;
	if(!pending.erase(receipt->requestID))
	{
		// Not an adventure request: the battle controller sent it through the shared callback.
		if(!receipt->result && battleAI)
			battleAI->battleRequestRejected();
		return;
	}
	const int request = static_cast<int>(receipt->requestID);
	if(governanceReceipt && *governanceReceipt == request)
	{
		skipGovernors = !receipt->result;
		governanceReceipt.reset();
	}
	if(auto answer = answers.extract(request))
		settleAnswer(answer.mapped(), receipt->result);
	else if(endTurnReceipt && *endTurnReceipt == request)
		settleEndTurn(receipt->result);
	else
		settleCommand(request, receipt->result);
	advance();
}

void HorizonsAI::settleEndTurn(bool accepted)
{
	endTurnReceipt.reset();
	if(accepted)
	{
		unresolved.reset(); // No query was open after all.
		return;
	}
	ending = false;
	++rejectedEndTurns;
	logAi->warn("HorizonsAI player %s: the server refused EndTurn (%d in a row)", playerID.toString(), rejectedEndTurns);
	// Only an open query or a hero without a legal landing blocks EndTurn. A query
	// whose answers were all refused is the one this controller can still close.
	if(unresolved && rejectedEndTurns < maximumRejectedEndTurns)
	{
		auto retry = *std::exchange(unresolved, std::nullopt);
		retry.choice = retry.fallback;
		retry.sends = maximumAnswerSends - 1;
		submit(retry);
	}
}

void HorizonsAI::settleCommand(int request, bool accepted)
{
	const bool field = fieldReceipt && *fieldReceipt == request;
	if(field)
		fieldReceipt.reset();
	if(accepted)
	{
		rejectedCommands = 0;
		return;
	}
	// Town attempts are recorded before they are sent. A refused field command
	// leaves the hero in place, so retire its objective for the day explicitly.
	if(field && route)
		campaigns[movingHero].exhausted.insert(route->objective);
	if(++rejectedCommands >= maximumRejectedCommands)
	{
		logAi->warn("HorizonsAI player %s: %d commands in a row were refused, ending the turn", playerID.toString(), rejectedCommands);
		actions = maximumActions;
	}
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
	if(rejectedEndTurns >= maximumRejectedEndTurns)
	{
		// Stop instead of spinning. An accepted answer or the next turn resumes play.
		if(rejectedEndTurns++ == maximumRejectedEndTurns)
			logAi->error("HorizonsAI player %s: EndTurn was refused %d times in a row and no answer of this controller closed the blocking query; waiting",
				playerID.toString(), maximumRejectedEndTurns);
		return;
	}
	if(++actions <= maximumActions)
	{
		if(horizons::developTowns(*cb, townAttempts))
			return;
		if(!skipGovernors)
		{
			governanceReceipt = horizons::administerGovernors(*cb);
			if(governanceReceipt) return;
			skipGovernors = true;
		}
		if(commandHero())
			return;
	}
	if(landTraveler())
		return;
	horizons::reportKingdom(*cb, "end");
	ending = true;
	sent.reset();
	cb->endTurn();
	endTurnReceipt = sent;
}

bool HorizonsAI::commandHero()
{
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
			if(mobilize && town && horizons::canSwapGarrisonHero(*cb,*town) && townAttempts.emplace(town->id,-4).second)
			{
				cb->swapGarrisonHero(town);
				return true;
			}
			continue;
		}
		if(hero->movementPointsRemaining() <= 0 || resting.contains(hero->id) || (governorAtHome(hero) && !mobilize)) continue;
		auto & campaign = campaigns[hero->id];
		route = horizons::planAdventure(*cb, *hero, campaign);
		if(!route)
		{
			logAi->debug("HorizonsAI hero %d rests with %d movement: nothing worth a move", hero->id.getNum(), hero->movementPointsRemaining());
			resting.insert(hero->id);
			continue;
		}
		campaign.objective = route->objective;
		pooling = false;
		dispatch(*hero);
		return true;
	}
	return poolArmies();
}

void HorizonsAI::dispatch(const CGHeroInstance & hero)
{
	origin = hero.visitablePos();
	movingHero = hero.id;
	std::vector<int3> path;
	for(const auto & tile : route->steps)
		path.push_back(hero.convertFromVisitablePos(tile));
	logAi->debug("HorizonsAI hero %d objective %d at %s, utility %f estimated loss %llu",
		hero.id.getNum(), route->objective.object.getNum(), route->objective.tile.toString(), route->utility, route->loss);
	sent.reset();
	if(route->spell != SpellID::NONE)
		cb->castSpell(&hero,route->spell,route->steps.front());
	else if(route->activateTeleport)
		cb->moveHero(&hero,hero.pos,false,route->layer);
	else
		cb->moveHero(&hero, path, route->layer == EPathfindingLayer::AIR || route->layer == EPathfindingLayer::WATER, route->layer);
	fieldReceipt = sent;
}

bool HorizonsAI::poolArmies()
{
	// Nobody found anything worth a move. Two armies that are each too weak for the guards around
	// them may be strong enough as one: the weaker field armies walk to the strongest and give it
	// what its stack limits still admit. A governor away from its town is a field hero like any
	// other here; its office does not depend on where it stands.
	std::vector<const CGHeroInstance *> field;
	for(const auto * hero : cb->getHeroesInfo())
		if(!hero->isGarrisoned() && !(hero->getVisitedTown() && newHorizonsEstates::stewardedTown(*hero) == hero->getVisitedTown()))
			field.push_back(hero);
	const CGHeroInstance * carrier = nullptr;
	for(const auto * hero : field)
		if(!carrier || horizons::poolsInto(*carrier,*hero))
			carrier = hero;
	const int day = cb->getCalendar().getCurrentDay();
	for(const auto * donor : field)
	{
		if(donor == carrier || donor->movementPointsRemaining() <= 0 || pooled.contains(donor->id)
			|| !horizons::planDelivery(*donor,*carrier,day,std::nullopt,horizons::Handover::POOLING))
			continue;
		pooled.insert(donor->id);
		route = horizons::planRendezvous(*cb,*donor,*carrier,campaigns[donor->id]);
		if(!route)
			continue;
		logAi->debug("HorizonsAI hero %d pools its army into hero %d", donor->id.getNum(), carrier->id.getNum());
		pooling = true;
		dispatch(*donor);
		return true;
	}
	return false;
}

bool HorizonsAI::landTraveler()
{
	// The server refuses EndTurn while a flying or water-walking hero stands on a
	// tile where the day cannot end. Walk the engine's own same-day landing plan.
	if(rejectedCommands >= maximumRejectedCommands)
		return false;
	for(const auto * hero : cb->getHeroesInfo())
	{
		const auto plan = newHorizonsTravel::planRequiredLanding(*cb,*hero);
		if(plan && plan->steps.empty())
			continue;
		if(!plan || ++landings > maximumLandings)
		{
			if(townAttempts.emplace(hero->id,-6).second)
				logAi->error("HorizonsAI player %s: hero %d has no legal landing for the end of the day", playerID.toString(), hero->id.getNum());
			continue;
		}
		const auto & step = plan->steps.front();
		movingHero = hero->id;
		sent.reset();
		cb->moveHero(hero,hero->convertFromVisitablePos(step.destination),step.layer != EPathfindingLayer::LAND,step.layer);
		fieldReceipt = sent;
		return true;
	}
	return false;
}
