/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HorizonsAI.h"
#include "Artifacts.h"
#include "Caravans.h"
#include "GuardForecast.h"
#include "KingdomReport.h"
#include "Reinforcements.h"
#include "Retreat.h"
#include "RewardRows.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "Governance.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/ScopeGuard.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorProjectState.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/pathfinder/NewHorizonsMovement.h"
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
	// Also in a loaded match, whose save may say nothing about the piece.
	logAi->info("Computer player %s plays as the %s", playerID.toString(), difficultyChoices::key(horizons::computerPlay(*cb)));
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
	powerFirst = false;
	settledTowns.clear();
	strategyStale = true;
	ledger.clear();
	dawn.clear();
	for(const auto * hero : cb->getHeroesInfo())
		dawn[hero->id] = {hero->visitablePos(), hero->movementPointsRemaining()};
	horizons::reportKingdom(*cb, "start");
	exitsDue = true;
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
		settleCommand(request, receipt->packType, receipt->result);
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

void HorizonsAI::settleCommand(int request, int packType, bool accepted)
{
	const bool field = fieldReceipt && *fieldReceipt == request;
	if(field)
		fieldReceipt.reset();
	if(accepted)
	{
		rejectedCommands = 0;
		return;
	}
	logAi->debug("HorizonsAI player %s: the server refused a %s command (pack type %d)", playerID.toString(), field ? "field" : "town", packType);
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

AutocombatPreferences HorizonsAI::battlePreferences() const
{
	AutocombatPreferences result;
	result.play = horizons::computerPlay(*cb);
	return result;
}

void HorizonsAI::battleStart(const BattleID & battle, const CCreatureSet * attacker, const CCreatureSet * defender, int3 tile,
	const CGHeroInstance * attackerHero, const CGHeroInstance * defenderHero, BattleSide side, bool replayAllowed)
{
	std::optional<horizons::Projection> projection;
	if(playing && route)
		projection = horizons::Projection{movingHero, route->objective.object, static_cast<double>(route->loss)};
	const bool attacking = side == BattleSide::ATTACKER;
	record.start(battle, side, attacking ? attacker : defender, attacking ? attackerHero : defenderHero, projection);
	CAdventureAI::battleStart(battle, attacker, defender, tile, attackerHero, defenderHero, side, replayAllowed);
}

void HorizonsAI::activeStack(const BattleID & battle, const CStack * stack)
{
	// Asked once: a refused retreat comes back as a prompt for the battle controller. In Tournament mode a hero that leaves is as lost as a beaten one.
	if(const auto view = cbc->getBattle(battle); !fled.contains(battle) && view && !horizons::MatchPlan::read(*cb) && horizons::fleesFrom(*view, !cb->getTownsInfo().empty()))
	{
		fled.insert(battle);
		logAi->debug("HorizonsAI player %s flees from battle %d", playerID.toString(), battle.getNum());
		cbc->battleMakeUnitAction(battle, BattleAction::makeRetreat(view->battleGetMySide()));
		return;
	}
	CAdventureAI::activeStack(battle, stack);
}

void HorizonsAI::battleEnded()
{
	inCombat = false;
	strategyStale = true;
	answerUnresolved();
	decideHeroChoices();
	advance();
}

void HorizonsAI::battleEnd(const BattleID & battle, const BattleResult * result, QueryID id)
{
	CAdventureAI::battleEnd(battle,result,id);
	fled.erase(battle);
	record.end(battle, *result, playerID, cb->getCalendar().getCurrentDay());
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
	logAi->trace("HorizonsAI traversed player %s day %d hero %d from %s to %s",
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
	const auto * objective = cb->getObj(route->objective.object, false);
	if(objective && (objective->ID == Obj::TOWN || objective->ID == Obj::HERO || objective->ID == Obj::KEYMASTER || objective->ID == Obj::BORDERGUARD))
		strategyStale = true;
	route.reset();
}

void HorizonsAI::reviewStrategy()
{
	// Goals compare armies with guards. Recruits and hand-overs matter once they change an army noticeably.
	double troops = 0;
	for(const auto * hero : cb->getHeroesInfo())
		troops = std::max(troops, static_cast<double>(hero->getArmyStrength()));
	if(!strategyStale && std::abs(troops - reviewedTroops) <= 0.05 * reviewedTroops)
	{
		strategy.watch(*cb);
		return;
	}
	strategyStale = false;
	reviewedTroops = troops;
	strategy.reconsider(*cb);
}

horizons::Spending HorizonsAI::spending() const
{
	return powerFirst || (strategy.match() && strategy.match()->troopsFirst()) ? horizons::Spending::POWER_FIRST
		: strategy.shortOfPower() ? horizons::Spending::POWER : horizons::Spending::GROWTH;
}

std::vector<int64_t> HorizonsAI::townOutlook() const
{
	std::vector<int64_t> outlook{static_cast<int64_t>(strategy.threats().invasions().size()), static_cast<int64_t>(spending()), static_cast<int64_t>(townAttempts.size()), cb->howManyHeroes(false)};
	for(const auto & resource : cb->getResourceAmount())
		outlook.push_back(resource);
	for(const auto * town : cb->getTownsInfo())
	{
		outlook.insert(outlook.end(), {town->id.getNum(), static_cast<int64_t>(town->getArmyStrength())});
		for(const auto * hero : {town->getVisitingHero(), town->getGarrisonHero()})
			outlook.insert(outlook.end(), {hero ? hero->id.getNum() : -1, hero ? static_cast<int64_t>(hero->getArmyStrength()) : 0,
				hero ? hero->level : 0});
	}
	return outlook;
}

bool HorizonsAI::developTowns()
{
	// Heroes take many steps a turn, and the towns have nothing new to decide after most of them.
	if(townOutlook() == settledTowns)
		return false;
	settledTowns.clear();
	const int reserve = horizons::hallReserve(*cb, ledger);
	auto goal = horizons::dwellingGoal(*cb, ledger, reserve);
	if(goal && (!ledger.goal || ledger.goal->town != goal->town || ledger.goal->dwelling != goal->dwelling))
		logAi->debug("HorizonsAI town %d saves for dwelling %d: %d steps in %d days%s, holding %s", goal->town->id.getNum(), goal->dwelling.getNum(),
			static_cast<int>(goal->steps.size()), goal->days, goal->urgent ? " at the latest" : "", goal->held.toString());
	ledger.goal = std::move(goal);
	strategy.saveForHall(reserve + (ledger.goal ? ledger.goal->held[GameResID::GOLD] : 0));
	horizons::TownNeeds needs;
	needs.troopsFirst = strategy.match() && strategy.match()->troopsFirst();
	for(const auto & [town, invasion] : strategy.threats().invasions())
		needs.besieged.insert(town);
	const auto towns = cb->getTownsInfo();
	for(const auto * town : towns)
		if(towns.size() > 1 && strategy.threats().exposes(*town, horizons::adventureSettings().safety.hireDays))
			needs.exposed.insert(town->id);
	for(const auto & voyage : strategy.voyages())
		if(!voyage.built && voyage.boat == ObjectInstanceID::NONE)
			needs.harbours.insert(voyage.yard);
	for(const auto * town : towns)
		if(const auto * visitor = town->getVisitingHero(); visitor && !strategy.commands(*visitor))
			needs.escorts.emplace(visitor->id, strategy.troopRoom(*cb, *visitor));
	if(horizons::developTowns(*cb, townAttempts, spending(), needs, ledger) || shareArtifacts()
		|| horizons::sendCaravan(*cb, strategy, townAttempts, spending() == horizons::Spending::GROWTH ? reserve : 0))
		return true;
	settledTowns = townOutlook();
	return false;
}

bool HorizonsAI::developTownsOnly()
{
	samePaths = true; // Until the command's effects say otherwise.
	if(developTowns())
		return true;
	samePaths = false;
	return false;
}

bool HorizonsAI::shareArtifacts()
{
	for(const auto * hero : cb->getHeroesInfo())
	{
		// Once a day for each number of items: a hero looks again after a find.
		const int items = static_cast<int>(hero->artifactsWorn.size() + hero->artifactsInBackpack.size());
		if(townAttempts.emplace(hero->id, -10 - items).second && horizons::equip(*cb, *hero, nullptr))
			return true;
	}
	for(const auto * town : cb->getTownsInfo())
	{
		const auto * guest = town->getVisitingHero();
		const auto * resident = town->getGarrisonHero();
		if(!guest || !resident || guest->getOwner() != playerID)
			continue;
		const auto * wearer = resident->id == strategy.leader() || horizons::poolsInto(*guest, *resident) ? resident : guest;
		if(townAttempts.emplace(town->id, -9).second && horizons::equip(*cb, *wearer, wearer == guest ? resident : guest))
			return true;
	}
	return false;
}

void HorizonsAI::advance()
{
	if(!playing || submitting || ending || inMovement || inCombat || !pending.empty())
		return;
	submitting = true;
	submittingAdventure = this;
	const auto reset = vstd::makeScopeGuard([&](){ submittingAdventure = nullptr; submitting = false; });
	reconcileMove();
	if(std::exchange(samePaths, false))
		strategy.recheckRoutes(*cb);
	else
		strategy.forgetRoutes();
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
	if(decideHeroChoices())
		return;
	if(++actions <= maximumActions)
	{
		reviewStrategy();
		if(std::exchange(exitsDue, false))
		{
			horizons::reportExits(*cb, strategy, "start");
			if(const auto * match = strategy.match())
				match->report(*cb, strategy);
		}
		if(developTownsOnly())
			return;
		if(!skipGovernors)
		{
			governanceReceipt = horizons::administerGovernors(*cb);
			if(governanceReceipt)
			{
				ledger.clear();
				return;
			}
			skipGovernors = true;
		}
		if(launchBoat() || commandHero())
			return;
		if(!powerFirst && strategy.shortOfPower() && everyoneIdle())
		{
			powerFirst = true;
			if(developTownsOnly())
			{
				resting.clear();
				return;
			}
		}
	}
	if(landTraveler())
		return;
	reportIdleHeroes();
	horizons::reportExits(*cb, strategy, "end");
	horizons::reportKingdom(*cb, "end");
	ending = true;
	sent.reset();
	cb->endTurn();
	endTurnReceipt = sent;
}

bool HorizonsAI::commandHero()
{
	// A hero that cannot pay for a straight step on a road is done for the day.
	static const int cheapestStep = newHorizonsMovement::stepCost(false, true, false, true, false, false, true);
	const auto heroes = cb->getHeroesInfo();
	// A hero's strength is looked up in many rules: ask for each once.
	double fieldStrength = 0, reserveStrength = -1;
	const CGHeroInstance * reserve = nullptr;
	for(const auto * hero : heroes)
	{
		const auto strength = static_cast<double>(hero->getTotalStrength());
		if(!hero->isGarrisoned() && !horizons::governorAtHome(*hero))
			fieldStrength = std::max(fieldStrength, strength);
		if(strength > reserveStrength)
		{
			reserveStrength = strength;
			reserve = hero;
		}
	}
	// A spare governor may accumulate several weeks of recruits. Keep a
	// comparable field army in charge, but let a substantially stronger
	// reserve lead a campaign while its former commander can handle raids.
	for(const auto * hero : heroes)
	{
		const bool mobilize = hero == reserve && reserveStrength > 1.5 * fieldStrength;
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
		if(hero->movementPointsRemaining() < cheapestStep || resting.contains(hero->id) || (!mobilize && horizons::keepsHome(*cb, *hero))) continue;
		auto & campaign = campaigns[hero->id];
		route = horizons::planAdventure(*cb, *hero, campaign, strategy);
		pooling = (route && route->handover) || (!horizons::keepsHome(*cb, *hero) && gatherForGoal(*hero));
		if(!route)
		{
			logAi->trace("HorizonsAI hero %d rests with %d movement: nothing worth a move", hero->id.getNum(), hero->movementPointsRemaining());
			resting.insert(hero->id);
			continue;
		}
		if(!pooling)
			campaign.objective = route->objective;
		dispatch(*hero);
		return true;
	}
	return poolArmies();
}

void HorizonsAI::dispatch(const CGHeroInstance & hero)
{
	origin = hero.visitablePos();
	movingHero = hero.id;
	if(const auto army = route->uncounted)
	{
		// The number decides whether the fight is still wanted. No step was made, so the objective stays open.
		route.reset();
		cb->inspectNeutralArmy(*army);
		return;
	}
	std::vector<int3> path;
	for(const auto & tile : route->steps)
		path.push_back(hero.convertFromVisitablePos(tile));
	logAi->trace("HorizonsAI hero %d objective %d at %s, utility %f estimated loss %llu",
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

bool HorizonsAI::idle(const CGHeroInstance & hero) const
{
	const auto morning = dawn.find(hero.id);
	return morning != dawn.end() && !hero.isGarrisoned() && morning->second.first == hero.visitablePos()
		&& morning->second.second > 0 && hero.movementPointsRemaining() >= 0.9 * morning->second.second;
}

bool HorizonsAI::everyoneIdle() const
{
	const auto heroes = cb->getHeroesInfo();
	return std::ranges::all_of(heroes, [this](const CGHeroInstance * hero) { return hero->isGarrisoned() || idle(*hero); });
}

void HorizonsAI::reportIdleHeroes()
{
	if(!logAi->isDebugEnabled())
		return;
	const auto * obstacle = strategy.obstacle();
	for(const auto * hero : cb->getHeroesInfo())
	{
		if(!idle(*hero))
			continue;
		std::string why = "nothing-left";
		if(horizons::holdsThreatenedTown(*cb, *hero, strategy))
			why = "defends";
		else if(horizons::governorAtHome(*hero) && !resting.contains(hero->id))
			why = "governs";
		else if(!resting.contains(hero->id))
			why = "turn-cut"; // Refused commands or the decision limit ended the day first.
		else if(obstacle)
			why = horizons::reason(*obstacle);
		logAi->debug("HorizonsAI idle player %s day %d hero %d power %.0f reason %s | %s", playerID.toString(),
			cb->getCalendar().getCurrentDay(), hero->id.getNum(), horizons::fieldPower(*hero), why,
			obstacle ? horizons::describe(*obstacle) : "no goal is out of reach");
	}
}

bool HorizonsAI::handOver(const CGHeroInstance & donor, const CGHeroInstance & carrier)
{
	if(donor.id == carrier.id || donor.movementPointsRemaining() <= 0 || pooled.contains(donor.id)
		|| !horizons::planDelivery(donor,carrier,cb->getCalendar().getCurrentDay(),std::nullopt,horizons::Handover::POOLING)
		|| horizons::holdsThreatenedTown(*cb,donor,strategy))
		return false;
	pooled.insert(donor.id);
	route = horizons::planRendezvous(*cb,donor,carrier,campaigns[donor.id],strategy);
	if(!route)
		return false;
	logAi->debug("HorizonsAI hero %d pools its army into hero %d", donor.id.getNum(), carrier.id.getNum());
	pooling = true;
	dispatch(donor);
	return true;
}

bool HorizonsAI::gatherForGoal(const CGHeroInstance & donor)
{
	// One goal is out of reach for each army but not for all of them together. Bringing the carrier
	// troops is worth the share of the shortfall they cover, and competes with the donor's own work.
	const auto & gathering = strategy.gathering();
	const auto * carrier = gathering ? cb->getHero(gathering->goal.carrier) : nullptr;
	if(!carrier || carrier->getOwner() != playerID || carrier->id == donor.id || pooled.contains(donor.id))
		return false;
	const auto delivery = horizons::planDelivery(donor,*carrier,cb->getCalendar().getCurrentDay(),std::nullopt,horizons::Handover::POOLING);
	if(!delivery || horizons::holdsThreatenedTown(*cb,donor,strategy))
		return false;
	const double worth = gathering->goal.value * std::min(1.0, delivery->value / std::max(1.0, gathering->shortfall));
	auto meeting = horizons::planRendezvous(*cb,donor,*carrier,campaigns[donor.id],strategy,worth);
	if(!meeting || (route && route->utility >= meeting->utility))
		return false;
	logAi->debug("HorizonsAI hero %d brings its army to hero %d", donor.id.getNum(), carrier->id.getNum());
	pooled.insert(donor.id);
	route = std::move(meeting);
	return true;
}

bool HorizonsAI::poolArmies()
{
	// Nobody found anything worth a move. Two armies that are each too weak for the guards around
	// them may be strong enough as one: the weaker field armies walk to the strongest and give it
	// what its stack limits still admit. A governor away from its town is a field hero like any
	// other here; its office does not depend on where it stands.
	std::vector<const CGHeroInstance *> field;
	for(const auto * hero : cb->getHeroesInfo())
		if(!hero->isGarrisoned() && !horizons::governorAtHome(*hero))
			field.push_back(hero);
	const CGHeroInstance * carrier = nullptr;
	for(const auto * hero : field)
		if(!carrier || horizons::poolsInto(*carrier,*hero))
			carrier = hero;
	return std::ranges::any_of(field, [&](const CGHeroInstance * donor) { return handOver(*donor, *carrier); });
}

bool HorizonsAI::launchBoat()
{
	for(const auto & voyage : strategy.voyages())
	{
		const auto * yard = cb->getObj(voyage.yard, false);
		const auto heroes = cb->getHeroesInfo();
		const bool manned = yard && std::ranges::any_of(heroes, [&](const CGHeroInstance * hero)
			{ return !hero->isGarrisoned() && hero->visitablePos() == yard->visitablePos() && strategy.boatWorth(*cb, *hero, voyage.yard) > 0; });
		if(!manned || !townAttempts.emplace(voyage.yard,-7).second)
			continue;
		logAi->debug("HorizonsAI player %s day %d builds a boat at %s, worth %.0f", playerID.toString(), cb->getCalendar().getCurrentDay(),
			yard->visitablePos().toString(), voyage.worth);
		cb->buildBoat(horizons::yardAt(*cb, voyage.yard));
		strategyStale = true;
		resting.clear();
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
