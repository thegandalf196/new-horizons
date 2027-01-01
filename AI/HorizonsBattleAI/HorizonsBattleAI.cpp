#include "StdInc.h"
#include "HorizonsBattleAI.h"
#include "EnchantedAttackChoice.h"
#include "HeroActions.h"
#include "PlayLevels.h"
#include "SupportMachines.h"
#include "BeastValuations.h"
#include "../../lib/CStack.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsDreadCavalry.h"
#include "AttackForecast.h"
#include "OpportunityTolls.h"
#include "PathHazards.h"
#include "ShooterDisengagement.h"
#include "SiegeTactics.h"
#include "../../lib/battle/NewHorizonsDemonicGating.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/battle/engagement/EngagementCache.h"
#include "../../lib/spells/CSpell.h"
#include <numeric>

namespace
{
struct Choice
{
	BattleAction action;
	double score;

	void offer(BattleAction candidate, double value)
	{
		if(value > score)
		{
			action = std::move(candidate);
			score = value;
		}
	}
};

double damageValue(const battle::Unit & unit, const DamageRange & damage)
{
	return horizonsCombat::healthValue(unit, std::min<double>(unit.getAvailableHealth(), damage.min * 0.5 + damage.max * 0.5));
}

double enemyDamageValue(const battle::Unit & unit, const DamageRange & damage)
{
	const double value = damageValue(unit, horizonsCombat::lastingDamage(unit, damage));
	// Blind and petrification end on a physical hit. A lethal attack is still
	// worth its full value, while a scratch can return a powerful stack to play.
	static const auto persistsAfterHit = Selector::type()(BonusType::NOT_ACTIVE).And(CSelector(Bonus::UntilBeingAttacked).Not());
	if(value > 0 && unit.hasBonusOfType(BonusType::NOT_ACTIVE) && !unit.hasBonus(persistsAfterHit))
	{
		const double survivors = horizonsCombat::healthValue(unit, unit.getAvailableHealth()) - value;
		return value - 0.25 * survivors;
	}
	return value;
}

/// What an attack also deals to further units: harm to enemies counts for it, harm to friends against it.
double sharedValue(const CPlayerBattleCallback & battle, const CStack & actor,
	const horizonsBattleForecast::AttackForecast & forecast)
{
	double net = 0;
	for(const auto & [victim, damage] : forecast.shared)
		if(const auto * other = battle.battleGetUnitByID(victim))
			net += battle.battleMatchActionController(&actor, other) ? enemyDamageValue(*other, {damage, damage})
				: -damageValue(*other, {damage, damage});
	return net;
}

struct MeleeReply
{
	const battle::Unit * enemy;
	BattleHexArray threatened;
	double value;
};

std::vector<MeleeReply> meleeReplies(const CPlayerBattleCallback & battle, const CStack & actor, const battle::Units & units)
{
	std::vector<MeleeReply> replies;
	if(!actor.getPosition().isAvailable())
		return replies;
	for(const auto * enemy : units)
	{
		if(!enemy->willMove() || !enemy->getPosition().isAvailable()
			|| !battle.battleCanAttackUnitAction(enemy, &actor))
			continue;
		const auto strike = horizonsBattleForecast::forecast(battle, BattleAttackInfo(enemy, &actor, 0, false),
			horizonsBattleForecast::strikeCount(battle, *enemy, false), false);
		MeleeReply reply{enemy, {}, damageValue(actor, strike.damage)};
		// Use only landing squares accessible in our view. The union is computed
		// once per enemy, then reused for every footprint the active stack considers.
		reply.threatened.insert(enemy->getSurroundingHexes());
		for(const auto approach : battle.battleGetAvailableHexes(enemy, false))
			reply.threatened.insert(enemy->getSurroundingHexes(approach));
		replies.push_back(std::move(reply));
	}
	return replies;
}

double exposure(const std::vector<MeleeReply> & replies, const CStack & actor, BattleHex position,
	const battle::Unit * hit = nullptr, double survivingFraction = 1)
{
	if(!position.isAvailable())
		return 0;
	double largest = 0;
	for(const auto & reply : replies)
		if(std::ranges::any_of(actor.getHexes(position), [&](BattleHex hex) { return reply.threatened.contains(hex); }))
			largest = std::max(largest, reply.value * (reply.enemy == hit ? survivingFraction : 1.0));
	return largest;
}

double suppressibleVolley(const CPlayerBattleCallback & battle, const CStack & blocker, const battle::Unit & shooter,
	const battle::Units & units, const BattleHexArray & contact)
{
	if(contact.empty() || !shooter.willMove() || shooter.canShootBlocked() || shooter.unitOwner() == blocker.unitOwner()
		|| !battle.battleCanShoot(&shooter))
		return 0;
	const int shots = horizonsBattleForecast::strikeCount(battle, shooter, true);
	double best = 0;
	for(const auto * ally : units)
	{
		if(ally == &blocker || !battle.battleMatchActionController(&blocker, ally, true))
			continue;
		for(const auto tile : ally->getHexes())
			if(battle.battleCanShootAction(&shooter, tile))
			{
				BattleAttackInfo shot(&shooter, ally, 0, true);
				shot.attackerPos = shooter.getPosition();
				shot.defenderPos = tile;
				best = std::max(best, damageValue(*ally, horizonsBattleForecast::forecast(battle, shot, shots, false).damage));
			}
	}
	return best;
}

BattleAction siege(const CPlayerBattleCallback & battle, const CStack & actor)
{
	if(const auto part = horizonsCombat::catapultTarget(battle))
	{
		auto action = BattleAction::makeNoAction(&actor);
		action.actionType = EActionType::CATAPULT;
		action.aimToHex(battle.wallPartToBattleHex(*part));
		return action;
	}
	return BattleAction::makeDefend(&actor);
}

void considerGate(Choice & choice, const CPlayerBattleCallback & battle, const CStack & actor, const battle::Units & living)
{
	if(actor.unitSide() != battle.battleGetMySide())
		return;
	for(auto creature : newHorizonsDemonicGating::availableTypes(battle, actor, actor.unitSide()))
	{
		const bool shooter = creature.toCreature()->hasBonusOfType(BonusType::SHOOTER);
		for(int tile = 0; tile < GameConstants::BFIELD_SIZE; ++tile)
		{
			const BattleHex position(tile);
			if(!position.isAvailable() || BattleHex::getDistance(actor.getPosition(), position) > 5)
				continue;
			auto request = BattleAction::makeNoAction(&actor);
			request.actionType = EActionType::DEMONIC_GATING;
			request.gatingCreature = creature;
			request.aimToHex(position);
			const auto plan = newHorizonsDemonicGating::plan(battle, request);
			if(!plan)
				continue;
			int nearest = GameConstants::BFIELD_WIDTH;
			for(const auto * enemy : living)
				if(battle.battleMatchActionController(&actor, enemy) && enemy->getPosition().isAvailable())
					nearest = std::min(nearest, int(BattleHex::getDistance(position, enemy->getPosition())));
			const double placement = shooter ? std::clamp(nearest, 1, 5) * 0.035 : 0.18 / std::max(1, nearest);
			const double value = double(plan->count) * creature.toCreature()->getAIValue()
				* (0.3 + placement + (plan->atEndOfRound ? 0.1 : 0) + (plan->freeActivation ? 1.0 : 0));
			choice.offer(std::move(request), value);
		}
	}
}

template<typename Allow>
BattleHex approach(const ReachabilityInfo & reach, const BattleHexArray & destinations, BattleHex goal, const Allow & allowed)
{
	if(reach.params.flying)
	{
		BattleHex best = reach.params.startPosition;
		for(const auto hex : destinations)
			if(BattleHex::getDistance(hex, goal) < BattleHex::getDistance(best, goal) && allowed(hex))
				best = hex;
		return best;
	}
	while(goal.isAvailable() && goal != reach.params.startPosition && (!destinations.contains(goal) || !allowed(goal)))
	{
		const auto previous = reach.predecessors[goal.toInt()];
		if(!previous.isAvailable() || reach.distances[previous.toInt()] >= reach.distances[goal.toInt()])
			return BattleHex::INVALID;
		goal = previous;
	}
	return goal;
}

BattleAction chooseStackAction(const CPlayerBattleCallback & battle, const CStack & actor, const horizons::PlayLevel & level)
{
	const bool dread = actor.dreadCavalryState.pending;
	const bool shootingOnly = actor.rangedFollowUpDamagePercent > 0;
	const bool movementOnly = !dread && actor.pursuitMovementRemaining > 0;
	const bool movedThisAct = actor.hasMovedThisActivation();
	const bool continuation = dread || shootingOnly || movementOnly;
	if((dread && !battle.battleHasPendingDreadCavalry(&actor))
		|| (shootingOnly && !battle.battleCanTakeRangedFollowUp(&actor)))
		return BattleAction::makeNoAction(&actor);
	if(!continuation && !movedThisAct && actor.isCatapult())
		return siege(battle, actor);
	if(!continuation && !movedThisAct && actor.isFirstAidTent())
		return horizonsCombat::tentAction(battle, actor);

	const auto reach = !movedThisAct && actor.getPosition().isAvailable() ? battle.getReachability(&actor) : ReachabilityInfo{};
	auto destinations = !movedThisAct && actor.getPosition().isAvailable() ? battle.battleGetAvailableHexes(reach, &actor, false) : BattleHexArray{};
	destinations.insert(actor.getPosition());
	horizonsCombat::OpportunityTolls tolls(battle, actor, reach);
	horizonsCombat::PathHazards hazards(battle, actor, reach);
	horizonsCombat::ShooterDisengagement leaving(battle, actor);
	Choice attack{BattleAction::makeNoAction(&actor), continuation ? 0.0 : -std::numeric_limits<double>::infinity()};
	Choice movement{BattleAction::makeDefend(&actor), 0.0};
	const auto living = battle.battleAliveUnits();
	const int meleeStrikes = horizonsBattleForecast::strikeCount(battle, actor, false);
	const int rangedStrikes = horizonsBattleForecast::strikeCount(battle, actor, true);
	const auto replies = meleeReplies(battle, actor, living);
	const double standingRisk = exposure(replies, actor, actor.getPosition());
	const double armyValue = horizonsCombat::healthValue(actor, actor.getAvailableHealth());
	bool hasFriendlyShooting = false;
	bool hasEnemyShooting = false;
	for(const auto * unit : living)
		if(unit->canMove() && battle.battleCanShoot(unit))
		{
			if(battle.battleMatchActionController(&actor, unit))
				hasEnemyShooting = true;
			else if(unit != &actor)
				hasFriendlyShooting = true;
		}
	bool waitForApproach = false;
	const bool canWait = !continuation && !movedThisAct && !actor.waitedThisTurn && !actor.hasBonusOfType(BonusType::SIEGE_WEAPON);
	const bool canDelayAdvance = level.waits && canWait && !hasEnemyShooting && !replies.empty() && standingRisk == 0;
	for(const auto * target : living)
	{
		if(!battle.battleMatchActionController(&actor, target) || target->isGhost() || target->isInvincible())
			continue;
		if(!movementOnly && !dread)
		{
			bool shotFromHere = false;
			for(const auto hit : target->getHexes())
				if(battle.battleCanShootAction(&actor, hit))
				{
					shotFromHere = true;
					BattleAttackInfo info(&actor, target, 0, true);
					info.attackerPos = actor.getPosition();
					info.defenderPos = hit;
					const auto estimate = horizonsBattleForecast::forecast(battle, info, rangedStrikes, false);
					auto shot = BattleAction::makeShotAttack(&actor, target);
					shot.target.clear();
					shot.aimToHex(hit);
					const auto poison = horizonsCombat::venomShotValue(battle, info, std::midpoint(estimate.damage.min, estimate.damage.max));
					attack.offer(std::move(shot), enemyDamageValue(*target, estimate.damage) - damageValue(actor, estimate.counter)
						+ poison + sharedValue(battle, actor, estimate));
				}
			// Two-step move-into-Range-and-shoot: if this shooter cannot shoot target from its
			// current hex (out of Range or blocked), consider moving to a hex in Range to fire 1 shot.
			if(!shotFromHere && !movedThisAct && actor.isShooter() && actor.canShoot() && target->getPosition().isAvailable())
			{
				const int range = actor.getShootingRangeDistance();
				const bool canShootBlocked = actor.hasBonusOfType(BonusType::FREE_SHOOTING);
				BattleHex bestFrom = BattleHex::INVALID;
				double bestScore = 0.0;
				for(const auto from : destinations)
				{
					if(!from.isAvailable() || from == actor.getPosition())
						continue;
					if(!battle.isEnemyUnitWithinSpecifiedRange(from, target, range))
						continue;
					if(!canShootBlocked)
					{
						bool blocked = false;
						for(const auto * enemy : living)
							if(enemy && enemy->alive() && battle.battleMatchActionController(&actor, enemy)
								&& battle.isMeleeAttackPossible(&actor, enemy, from))
							{
								blocked = true;
								break;
							}
						if(blocked)
							continue;
					}
					BattleAttackInfo info(&actor, target, 0, true);
					info.attackerPos = from;
					info.defenderPos = target->getPosition();
					const auto estimate = horizonsBattleForecast::forecast(battle, info, 1, false);
					const double shot = tolls.to(from).arriving * enemyDamageValue(*target, estimate.damage);
					const double val = shot + leaving.laterVolley(from, shot) - damageValue(actor, estimate.counter)
						- tolls.to(from).value - hazards.to(from)
						- level.exposure * std::max(0.0, exposure(replies, actor, from) - standingRisk);
					if(val > bestScore)
					{
						bestScore = val;
						bestFrom = from;
					}
				}
				if(bestFrom.isAvailable())
					attack.offer(BattleAction::makeMove(&actor, bestFrom), bestScore);
			}
		}
		if(shootingOnly || !target->getPosition().isAvailable())
			continue;
		BattleHexArray contact;
		if(level.blocksShooters && !dread && !movedThisAct && target->isShooter())
			for(const auto hex : target->getAttackableHexes(&actor))
				if(destinations.contains(hex) && hex != actor.getPosition())
					contact.insert(hex);
		const double deniedShot = 0.75 * suppressibleVolley(battle, actor, *target, living, contact);
		if(deniedShot > 0)
			for(const auto landing : contact)
			{
				// Walking into contact does not draw retaliation. It can deny a
				// volley even when the same blocker's melee attack would kill it.
				const double risk = exposure(replies, actor, landing) + tolls.to(landing).value + hazards.to(landing);
				const auto value = deniedShot - risk;
				if(value > 0)
					attack.offer(BattleAction::makeMove(&actor, landing), value);
			}
		if(!movementOnly && battle.battleCanAttackUnitAction(&actor, target)
			&& (!dread || newHorizonsDreadCavalry::permitsTarget(battle, &actor, target)))
		{
			for(const auto from : destinations)
			{
				if(!battle.isMeleeAttackPossibleWithLongReach(&actor, target, from))
					continue;
				const int steps = static_cast<int>(reach.distances[from.toInt()]);
				BattleAttackInfo info(&actor, target, steps, false, battle.battleGetDreadCavalryDamagePercent(&actor));
				info.attackerPos = from;
				info.voluntaryTravelDistance = steps;
				info.voluntaryFlightDistance = reach.params.flying ? steps : 0;
				const auto damage = horizonsBattleForecast::forecast(battle, info, meleeStrikes, true);
				// What is struck down on the way there neither strikes nor is struck back.
				const auto & toll = tolls.to(from);
				double value = toll.arriving * (enemyDamageValue(*target, damage.damage) - damageValue(actor, damage.counter))
					- toll.value - hazards.to(from);
				value += sharedValue(battle, actor, damage)
					+ horizonsCombat::parasitismValue(info, std::midpoint(damage.damage.min, damage.damage.max));
				const auto finalHex = actor.hasBonusOfType(BonusType::RETURN_AFTER_STRIKE) ? actor.getPosition() : from;
				const double survivors = std::max(0.0, 1.0 - (damage.damage.min * 0.5 + damage.damage.max * 0.5) / target->getAvailableHealth());
				value -= level.exposure * (exposure(replies, actor, finalHex, target, survivors) - standingRisk);
				if(deniedShot > 0 && contact.contains(finalHex) && damage.counter.max < actor.getAvailableHealth())
					value += deniedShot * survivors;
				attack.offer(BattleAction::makeMeleeAttack(&actor, target, from), value);
			}
		}
		if(dread || movedThisAct || !actor.getPosition().isAvailable())
			continue;
		BattleHex goal;
		const auto distance = reach.distToNearestNeighbour(&actor, target, &goal);
		if(distance == 0 || distance >= ReachabilityInfo::INFINITE_DIST || !goal.isAvailable())
			continue;
		// Stop short of a step that draws a costly strike or enters a hazard; walk through one only when no other advance is left.
		auto destination = approach(reach, destinations, goal, [&](BattleHex hex)
		{
			return tolls.to(hex).value + hazards.to(hex) <= armyValue * 0.03;
		});
		if(!destination.isAvailable() || destination == actor.getPosition())
			destination = approach(reach, destinations, goal, [](BattleHex) { return true; });
		if(!destination.isAvailable() || destination == actor.getPosition())
			continue;
		double increasedRisk = std::max(0.0, exposure(replies, actor, destination) - standingRisk)
			+ tolls.to(destination).value + hazards.to(destination);
		if(!continuation && increasedRisk > armyValue * 0.10 && !hasEnemyShooting)
		{
			const auto safe = approach(reach, destinations, goal, [&](BattleHex hex)
			{
				return exposure(replies, actor, hex) <= standingRisk && tolls.to(hex).value == 0 && hazards.to(hex) == 0;
			});
			if(safe.isAvailable() && safe != actor.getPosition())
			{
				destination = safe;
				increasedRisk = 0;
			}
			else if(level.waits && (canWait || hasFriendlyShooting))
			{
				waitForApproach = true;
				continue;
			}
		}
		const double priority = (target->isShooter() ? 1.5 : 1.0) / distance;
		movement.offer(BattleAction::makeMove(&actor, destination), priority / (1.0 + increasedRisk / std::max(1.0, armyValue)));
	}
	if(!continuation && !movedThisAct)
		considerGate(attack, battle, actor, living);
	if(!continuation)
		if(auto cast = horizonsCombat::creatureAction(battle, actor, std::max(0.0, attack.score)))
			return *cast;
	if(movedThisAct)
		return attack.action.actionType != EActionType::NO_ACTION && attack.score >= 0
			? attack.action : BattleAction::makeDefend(&actor);
	// Unthreatened Wyverns Hold to lay eggs unless an attack is worth more.
	if(!continuation && !hasEnemyShooting && standingRisk == 0
		&& horizonsCombat::clutchValue(actor) > std::max(0.0, attack.score))
		return BattleAction::makeDefend(&actor);
	if(attack.action.actionType != EActionType::NO_ACTION
		&& (attack.score >= 0 || continuation || !waitForApproach || (actor.waitedThisTurn && !hasFriendlyShooting)))
		return attack.action;
	if(dread || shootingOnly)
		return BattleAction::makeNoAction(&actor);
	// Waiting preserves this entire activation. Against uncommitted melee
	// troops, let them reveal their landing before spending an uncontested move.
	if(canDelayAdvance && movement.score > 0)
		return BattleAction::makeWait(&actor);
	if(movement.score > 0)
		return movement.action;
	if(canWait)
		return BattleAction::makeWait(&actor);
	if(continuation)
		return BattleAction::makeNoAction(&actor);
	if(auto advance = horizonsCombat::closeUpToTheWalls(battle, actor, reach, destinations))
		return *advance;
	return BattleAction::makeDefend(&actor);
}
}

double horizonsCombat::healthValue(const battle::Unit & unit, double hitPoints)
{
	return hitPoints * unit.creatureId().toCreature()->getAIValue() / std::max<int64_t>(1, unit.getMaxHealth());
}

double horizonsCombat::armyValue(const battle::Unit & unit)
{
	return healthValue(unit, static_cast<double>(unit.getAvailableHealth()));
}

HorizonsBattleAI::~HorizonsBattleAI()
{
	if(cb)
		cb->waitTillRealize = previousWait;
}

void HorizonsBattleAI::initBattleInterface(std::shared_ptr<Environment> env, std::shared_ptr<CBattleCallback> callback)
{
	initBattleInterface(std::move(env), std::move(callback), {});
}

void HorizonsBattleAI::initBattleInterface(std::shared_ptr<Environment>, std::shared_ptr<CBattleCallback> callback,
	AutocombatPreferences settings)
{
	if(cb)
		cb->waitTillRealize = previousWait;
	cb = std::move(callback);
	previousWait = cb->waitTillRealize;
	cb->waitTillRealize = false;
	preferences = settings;
	lastHeroOffer.reset();
	pendingDeployment.reset();
	rejectedUnit.reset();
	rejections = 0;
	lastOrder.reset();
	heroRequestPending = false;
	refusedOrders.clear();
}

void HorizonsBattleAI::actionStarted(const BattleID & battleID, const BattleAction & action)
{
	if(action.side != cb->getBattle(battleID)->battleGetMySide())
		return;
	if(action.actionType == EActionType::HERO_COMMAND)
		logAi->info("HorizonsBattleAI accepted Order battle=%d side=%d command=%s", battleID.getNum(), static_cast<int>(action.side), heroCommands::key(action.command));
	if((action.actionType == EActionType::HERO_SPELL || action.actionType == EActionType::MONSTER_SPELL) && action.spell.hasValue())
		logAi->info("HorizonsBattleAI accepted spell battle=%d side=%d spell=%s", battleID.getNum(), static_cast<int>(action.side), action.spell.toSpell()->getJsonKey());
	if(action.actionType == EActionType::DEMONIC_GATING && action.gatingCreature.hasValue())
		logAi->info("HorizonsBattleAI accepted Gate battle=%d side=%d creature=%s", battleID.getNum(), static_cast<int>(action.side), action.gatingCreature.toCreature()->getJsonKey());
}

void HorizonsBattleAI::activeStack(const BattleID & battleID, const CStack * stack)
{
	// Every candidate hex describes the same pairs of units again.
	const battle::engagement::DescriptionScope described;
	const auto battle = cb->getBattle(battleID);
	const auto prompt = std::make_tuple(battleID, battle->battleGetRound(), battle->getBattle()->getActivationSerial(), stack->unitId());
	const bool heroRefused = std::exchange(heroRequestPending, false) && !horizonsCombat::orderRequired(*battle);
	if(std::exchange(rejectedUnit, std::nullopt) == std::optional<uint32_t>(stack->unitId()))
	{
		if(!heroRefused)
		{
			recoverFromRejection(battleID, *battle, *stack);
			return;
		}
		leaveHeroOut(battleID, *stack, prompt);
	}
	census.begin(battleID, battle->battleGetMySide());
	const auto & level = horizons::playLevel(preferences.play);
	const auto selected = chooseStackAction(*battle, *stack, level);
	const bool required = horizonsCombat::orderRequired(*battle);
	lastOrder.reset();
	if(required || (lastHeroOffer != prompt && !stack->dreadCavalryState.pending))
		if(auto hero = horizonsCombat::heroAction(*battle, *stack, selected, preferences.enableSpellsUsage, level.heroActionShare, &census))
		{
			census.submitted();
			if(!horizonsCombat::isFreeOrder(*battle, *hero))
				lastHeroOffer = prompt;
			if(hero->actionType == EActionType::HERO_COMMAND)
				lastOrder = hero->command;
			heroRequestPending = true;
			cb->battleMakeSpellAction(battleID, *hero);
			return;
		}
	census.submitted();
	if(required && battle->getBattle()->getCrisisCommandState().chooser() == battle->battleGetMySide())
	{
		// No Order is worth issuing: decline the Crisis choice. A creature action is refused here.
		auto decline = BattleAction::makeNoAction(stack);
		decline.side = battle->battleGetMySide();
		cb->battleMakeUnitAction(battleID, decline);
		return;
	}
	if(required)
		logAi->error("HorizonsBattleAI battle=%d: the prompt requires an Order and none is available", battleID.getNum());
	// Autocombat that may not cast spells keeps the hero's Mana here too.
	cb->battleMakeUnitAction(battleID, preferences.enableSpellsUsage
		? horizonsCombat::withEnchantment(*battle, *stack, selected) : selected);
}
