#include "StdInc.h"
#include "HorizonsBattleAI.h"
#include "HeroActions.h"
#include "SupportMachines.h"
#include "../../lib/CStack.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsDreadCavalry.h"
#include "../../lib/battle/engagement/Engagement.h"
#include "../../lib/battle/NewHorizonsDemonicGating.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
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

struct AttackForecast
{
	DamageRange damage;
	DamageRange counter;
};

int strikeCount(const CPlayerBattleCallback & battle, const battle::Unit & unit, bool shot)
{
	const auto * state = dynamic_cast<const battle::CUnitState *>(&unit);
	if(shot && state && state->rangedFollowUpDamagePercent > 0)
		return 1;
	int strikes = battle::engagement::meleeBlowCount(battle, unit, battle.playerToSide(battle.battleGetActionController(&unit)))
		+ (shot ? unit.getTotalAttacks(true) - unit.getTotalAttacks(false) : 0);
	if(shot && state && state->shots.isLimited())
		strikes = std::min(strikes, state->shots.available());
	return std::max(1, strikes);
}

AttackForecast forecast(const CPlayerBattleCallback & battle, BattleAttackInfo hit, int strikes, bool priceCounter)
{
	if(!hit.shooting && (priceCounter || strikes > 1))
	{
		const auto described = battle::engagement::meleeEngagement(battle, *hit.attacker, *hit.defender,
			{hit.attackerPos, hit.chargeDistance, hit.voluntaryFlightDistance});
		if(described.supported())
		{
			const auto middle = battle::engagement::walk(battle, described, *hit.attacker, *hit.defender, battle::engagement::Roll::MID);
			return {{middle.dealt, middle.dealt}, {middle.taken, middle.taken}};
		}
	}
	DamageEstimation counter;
	const auto first = battle.battleEstimateDamage(hit, !hit.shooting && (priceCounter || strikes > 1) ? &counter : nullptr);
	if(strikes <= 1)
		return {first.damage, counter.damage};

	// Server resolves the ordinary melee counter between the first and second
	// blows. Damage these detached copies only; the real activation remains untouched.
	const auto attacker = hit.attacker->acquireState();
	const auto defender = hit.defender->acquireState();
	const auto health = defender->getAvailableHealth();
	auto openingDamage = std::midpoint(first.damage.min, first.damage.max);
	defender->damage(openingDamage);
	auto retaliation = std::midpoint(counter.damage.min, counter.damage.max);
	if(retaliation > 0)
		attacker->damage(retaliation);
	hit.attacker = attacker.get();
	hit.defender = defender.get();
	hit.chargeDistance = 0;
	hit.voluntaryTravelDistance = 0;
	hit.voluntaryFlightDistance = 0;
	for(int index = 1; index < strikes && attacker->alive() && defender->alive(); ++index)
	{
		attacker->afterAttack(hit.shooting, false);
		hit.ordinaryAttackIndex = index;
		hit.equipmentAttackIndex = index;
		const auto next = battle.battleEstimateDamage(hit).damage;
		auto applied = std::midpoint(next.min, next.max);
		if(applied <= 0)
			break;
		defender->damage(applied);
	}
	const auto damage = health - defender->getAvailableHealth();
	return {{damage, damage}, counter.damage};
}

double enemyDamageValue(const battle::Unit & unit, const DamageRange & damage)
{
	const double value = damageValue(unit, damage);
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

double collateral(const CPlayerBattleCallback & battle, const CStack & actor, const battle::Unit * target,
	BattleHex hit, const BattleAttackInfo & primary)
{
	double net = 0;
	for(const auto * other : battle.getAttackedCreatures(&actor, hit, primary.shooting, primary.attackerPos).first)
	{
		if(other == target)
			continue;
		auto info = primary;
		info.defender = other;
		info.defenderPos = other->getPosition();
		info.secondaryAttack = true;
		const auto damage = battle.battleEstimateDamage(info);
		net += battle.battleMatchActionController(&actor, other)
			? enemyDamageValue(*other, damage.damage) : -damageValue(*other, damage.damage);
	}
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
		const auto strike = forecast(battle, BattleAttackInfo(enemy, &actor, 0, false), strikeCount(battle, *enemy, false), false);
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
	const int shots = strikeCount(battle, shooter, true);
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
				best = std::max(best, damageValue(*ally, forecast(battle, shot, shots, false).damage));
			}
	}
	return best;
}

BattleAction siege(const CPlayerBattleCallback & battle, const CStack & actor)
{
	for(const auto part : {EWallPart::GATE, EWallPart::KEEP, EWallPart::UPPER_TOWER, EWallPart::BOTTOM_TOWER,
		EWallPart::OVER_GATE, EWallPart::BELOW_GATE, EWallPart::UPPER_WALL, EWallPart::BOTTOM_WALL})
	{
		if(part == EWallPart::GATE && battle.battleGetGateState() != EGateState::CLOSED)
			continue;
		if(!battle.isWallPartAttackable(part))
			continue;
		auto action = BattleAction::makeNoAction(&actor);
		action.actionType = EActionType::CATAPULT;
		action.aimToHex(battle.wallPartToBattleHex(part));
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

BattleAction chooseStackAction(const CPlayerBattleCallback & battle, const CStack & actor)
{
	const bool dread = actor.dreadCavalryState.pending;
	const bool shootingOnly = actor.rangedFollowUpDamagePercent > 0;
	const bool movementOnly = !dread && actor.pursuitMovementRemaining > 0;
	const bool continuation = dread || shootingOnly || movementOnly;
	if((dread && !battle.battleHasPendingDreadCavalry(&actor))
		|| (shootingOnly && !battle.battleCanTakeRangedFollowUp(&actor)))
		return BattleAction::makeNoAction(&actor);
	if(!continuation && actor.isCatapult())
		return siege(battle, actor);
	if(!continuation && actor.isFirstAidTent())
		return horizonsCombat::tentAction(battle, actor);

	const auto reach = actor.getPosition().isAvailable() ? battle.getReachability(&actor) : ReachabilityInfo{};
	auto destinations = actor.getPosition().isAvailable() ? battle.battleGetAvailableHexes(reach, &actor, false) : BattleHexArray{};
	destinations.insert(actor.getPosition());
	Choice attack{BattleAction::makeNoAction(&actor), continuation ? 0.0 : -std::numeric_limits<double>::infinity()};
	Choice movement{BattleAction::makeDefend(&actor), 0.0};
	const auto living = battle.battleAliveUnits();
	const int meleeStrikes = strikeCount(battle, actor, false);
	const int rangedStrikes = strikeCount(battle, actor, true);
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
	const bool canWait = !continuation && !actor.waitedThisTurn && !actor.hasBonusOfType(BonusType::SIEGE_WEAPON);
	const bool canDelayAdvance = canWait && !hasEnemyShooting && !replies.empty() && standingRisk == 0;
	for(const auto * target : living)
	{
		if(!battle.battleMatchActionController(&actor, target) || target->isGhost() || target->isInvincible())
			continue;
		if(!movementOnly && !dread)
			for(const auto hit : target->getHexes())
				if(battle.battleCanShootAction(&actor, hit))
				{
					BattleAttackInfo info(&actor, target, 0, true);
					info.attackerPos = actor.getPosition();
					info.defenderPos = hit;
					const auto estimate = forecast(battle, info, rangedStrikes, false);
					auto shot = BattleAction::makeShotAttack(&actor, target);
					shot.target.clear();
					shot.aimToHex(hit);
					const auto poison = horizonsCombat::venomShotValue(battle, info, std::midpoint(estimate.damage.min, estimate.damage.max));
					attack.offer(std::move(shot), enemyDamageValue(*target, estimate.damage) + poison + collateral(battle, actor, target, hit, info));
				}
		if(shootingOnly || !target->getPosition().isAvailable())
			continue;
		BattleHexArray contact;
		if(!dread && target->isShooter())
			for(const auto hex : target->getAttackableHexes(&actor))
				if(destinations.contains(hex) && hex != actor.getPosition())
					contact.insert(hex);
		const double deniedShot = 0.75 * suppressibleVolley(battle, actor, *target, living, contact);
		if(deniedShot > 0)
			for(const auto landing : contact)
			{
				// Walking into contact does not draw retaliation. It can deny a
				// volley even when the same blocker's melee attack would kill it.
				const double risk = exposure(replies, actor, landing);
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
				const auto damage = forecast(battle, info, meleeStrikes, true);
				double value = enemyDamageValue(*target, damage.damage) - damageValue(actor, damage.counter);
				value += collateral(battle, actor, target, target->getPosition(), info);
				const auto finalHex = actor.hasBonusOfType(BonusType::RETURN_AFTER_STRIKE) ? actor.getPosition() : from;
				const double survivors = std::max(0.0, 1.0 - (damage.damage.min * 0.5 + damage.damage.max * 0.5) / target->getAvailableHealth());
				value -= 0.60 * (exposure(replies, actor, finalHex, target, survivors) - standingRisk);
				if(deniedShot > 0 && contact.contains(finalHex) && damage.counter.max < actor.getAvailableHealth())
					value += deniedShot * survivors;
				attack.offer(BattleAction::makeMeleeAttack(&actor, target, from), value);
			}
		}
		if(dread || !actor.getPosition().isAvailable())
			continue;
		BattleHex goal;
		const auto distance = reach.distToNearestNeighbour(&actor, target, &goal);
		if(distance == 0 || distance >= ReachabilityInfo::INFINITE_DIST || !goal.isAvailable())
			continue;
		auto destination = approach(reach, destinations, goal, [](BattleHex) { return true; });
		if(!destination.isAvailable() || destination == actor.getPosition())
			continue;
		double increasedRisk = std::max(0.0, exposure(replies, actor, destination) - standingRisk);
		if(!continuation && increasedRisk > armyValue * 0.10 && !hasEnemyShooting)
		{
			const auto safe = approach(reach, destinations, goal, [&](BattleHex hex)
			{
				return exposure(replies, actor, hex) <= standingRisk;
			});
			if(safe.isAvailable() && safe != actor.getPosition())
			{
				destination = safe;
				increasedRisk = 0;
			}
			else if(canWait || hasFriendlyShooting)
			{
				waitForApproach = true;
				continue;
			}
		}
		const double priority = (target->isShooter() ? 1.5 : 1.0) / distance;
		movement.offer(BattleAction::makeMove(&actor, destination), priority / (1.0 + increasedRisk / std::max(1.0, armyValue)));
	}
	if(!continuation)
		considerGate(attack, battle, actor, living);
	if(!continuation)
		if(auto cast = horizonsCombat::creatureAction(battle, actor, std::max(0.0, attack.score)))
			return *cast;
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
	return continuation ? BattleAction::makeNoAction(&actor) : BattleAction::makeDefend(&actor);
}
}

double horizonsCombat::healthValue(const battle::Unit & unit, double hitPoints)
{
	return hitPoints * unit.creatureId().toCreature()->getAIValue() / std::max<int64_t>(1, unit.getMaxHealth());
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
	const auto battle = cb->getBattle(battleID);
	if(std::exchange(rejectedUnit, std::nullopt) == std::optional<uint32_t>(stack->unitId()))
	{
		recoverFromRejection(battleID, *battle, *stack);
		return;
	}
	const auto selected = chooseStackAction(*battle, *stack);
	const auto prompt = std::make_tuple(battleID, battle->battleGetRound(), battle->getBattle()->getActivationSerial(), stack->unitId());
	const bool required = horizonsCombat::orderRequired(*battle);
	lastOrder.reset();
	if(required || (lastHeroOffer != prompt && !stack->dreadCavalryState.pending))
		if(auto hero = horizonsCombat::heroAction(*battle, *stack, selected, preferences.enableSpellsUsage))
		{
			lastHeroOffer = prompt;
			if(hero->actionType == EActionType::HERO_COMMAND)
				lastOrder = hero->command;
			cb->battleMakeSpellAction(battleID, *hero);
			return;
		}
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
	cb->battleMakeUnitAction(battleID, selected);
}
