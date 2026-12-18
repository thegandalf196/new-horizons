/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementAfterHit.h"
#include "EngagementChecks.h"
#include "EngagementPath.h"
#include "EngagementShares.h"

#include "../CBattleInfoCallback.h"
#include "../AttackForecastScope.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsAerialSupremacy.h"
#include "../NewHorizonsArchery.h"
#include "../NewHorizonsAttackControllers.h"
#include "../NewHorizonsCoordinatedMarks.h"
#include "../../entities/hero/NewHorizonsAerialSupremacy.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
/// Whether `target` may answer with an Aerial Supremacy flight at all, wherever it stands: a
/// Griffin of a hero with the specialty, judged before the shots that may clear its way.
bool engagementAerial(const CBattleInfoCallback & battle, const Unit & target)
{
	if(target.creatureId() != CreatureID(CreatureID::decode("core:griffin"))
		&& target.creatureId() != CreatureID(CreatureID::decode("core:royalGriffin")))
		return false;
	const auto side = battle.playerToSide(battle.battleGetOwner(&target));
	return (side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
		&& newHorizonsHeroes::aerialSupremacyEnabled(battle.battleGetFightingHero(side));
}

/// Why the server might resolve this volley differently from its plain shots; empty when nothing does.
std::string engagementRangedUnsupported(const CBattleInfoCallback & battle, const Unit & shooter,
	const Unit & target, const cache::PairFacts & facts)
{
	if(!facts.unsupported.empty())
		return facts.unsupported;
	// Cannot be reached today: only a ballista has a pending follow-up, and pairFacts refuses
	// every war machine first. Kept for an ordinary shooter that may gain one.
	if(battle.battleHasPendingRangedFollowUp(&shooter))
		return "Master Gunner follow-up";
	if(engagementAerial(battle, target))
		return "Aerial Supremacy";
	return {};
}

/// A volley from `leg.from` at `percent` of the shots' damage, after the move there; `barrage`:
/// Relentless Barrage may repeat it.
Engagement engagementVolley(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target, const Leg & leg,
	int percent, bool barrage, BattleSide side)
{
	Engagement result{shooter.unitId(), target.unitId(), leg, {}, {}};
	const bool moved = leg.from != shooter.getPosition();
	// The target answers the shooter where it will stand.
	const auto placed = moved ? shooter.acquireState() : nullptr;
	if(placed)
		placed->setPosition(leg.from);
	const Unit * answered = placed ? placed.get() : &shooter;
	const BattleHex from = moved ? leg.from : BattleHex::INVALID;
	const Blow opening{.actor = shooter.unitId(), .victim = target.unitId(), .ranged = true, .actorPos = from,
		.damagePercent = percent};
	const auto facts = checks::pairFacts(battle, shooter, target, true);
	result.unsupported = engagementRangedUnsupported(battle, shooter, target, facts);
	result.actsBeforeFirstBlow = !facts.unsupported.empty() && facts.actsBeforeFirstBlow;
	if(result.supported() && moved)
	{
		result.unsupported = path::describe(battle, shooter, result);
		if(!result.supported())
			result.actsBeforeFirstBlow = true;
	}
	result.afterHit = facts.afterHit;
	result.afterHitRanged = true;
	result.relentlessTarget = target.unitId();
	result.relentlessPercent = battle.battleGetRelentlessAssaultDamagePercent(&shooter, &target);

	// The server's conditions in doShootActionCore, performOrdinaryRangedRetaliation and the
	// Counterfire reaction of makeAttack, read without consuming anything.
	const bool feathered = newHorizonsCoordinatedMarks::deniesRetaliation(battle, BattleAttackInfo(&shooter, &target, 0, true));
	const bool firstStrike = checks::strikesFirst(target, true, feathered);
	// An Aerial Supremacy flight answers in the same place, and may become possible only once
	// a shot has cleared its way: such a volley keeps the place and is not walked.
	const bool answers = !feathered && (engagementAerial(battle, target)
		|| (target.hasBonusOfType(BonusType::RANGED_RETALIATION) && !shooter.hasBonusOfType(BonusType::BLOCKS_RANGED_RETALIATION)
		&& battle.battleCanShootUnit(&target, answered, leg.from)));
	const bool counterfire = newHorizonsArchery::canUseCounterfire(battle.battleGetOwnerHero(&target), &target)
		&& battle.battleCanShootUnit(&target, answered, leg.from);

	const Blow answer{.actor = target.unitId(), .victim = shooter.unitId(), .role = BlowRole::RANGED_RETALIATION,
		.gate = BlowGate::ALSO_RETALIATION_LEFT, .ranged = true, .victimPos = from};
	Blow reaction = answer;
	reaction.role = BlowRole::COUNTERFIRE;
	reaction.gate = BlowGate::COUNTERFIRE_UNSPENT;
	if(side == BattleSide::NONE)
		side = blowSide(battle, shooter);
	const int count = std::max(1, blowCount(battle, shooter, side, true));
	for(int index = 0; index < count; ++index)
	{
		if(index == 0 && firstStrike && answers)
			result.blows.push_back(answer);
		Blow shot = opening;
		shot.index = index;
		result.blows.push_back(shot);
		if(counterfire)
			result.blows.push_back(reaction);
		if(index == 0 && !firstStrike && answers)
			result.blows.push_back(answer);
	}
	// Relentless Barrage repeats the volley at its own multiplier after shots that killed.
	if(const int repeated = barrage ? newHorizonsAttackControllers::barrageDamagePercent(battle, shooter) : 0; repeated != 0)
	{
		Blow barrageAnswer = answer;
		barrageAnswer.barrage = true;
		Blow barrageReaction = reaction;
		barrageReaction.barrage = true;
		if(firstStrike && answers)
			result.blows.push_back(barrageAnswer);
		for(int index = 0; index < count; ++index)
		{
			Blow repeat = opening;
			repeat.index = index;
			repeat.barrage = true;
			repeat.damagePercent = repeated;
			result.blows.push_back(repeat);
			if(counterfire)
				result.blows.push_back(barrageReaction);
			if(index == 0 && !firstStrike && answers)
				result.blows.push_back(barrageAnswer);
		}
	}
	if(result.supported())
		result.unsupported = afterHit::tooMany(battle, result, shooter, target);
	if(result.supported())
		result.shares = shares::describe(battle, result, shooter, target);
	if(result.supported())
		result.unsupported = checks::reactions(battle, result);
	if(result.supported())
		result.unsupported = checks::orders(battle, result);
	return result;
}
}

Engagement rangedEngagement(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target, BattleHex aim,
	BattleSide side)
{
	const AttackForecastScope forecastScope;
	return engagementVolley(battle, shooter, target, {shooter.getPosition(), 0, 0, aim}, 100, true, side);
}

Engagement skirmishEngagement(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target, const Leg & leg)
{
	const AttackForecastScope forecastScope;
	return engagementVolley(battle, shooter, target, leg, newHorizonsArchery::SKIRMISHER_DAMAGE_PERCENT, false, BattleSide::NONE);
}
}

VCMI_LIB_NAMESPACE_END
