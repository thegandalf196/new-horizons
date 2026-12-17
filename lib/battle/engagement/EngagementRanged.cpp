/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementAfterHit.h"
#include "EngagementChecks.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsAerialSupremacy.h"
#include "../NewHorizonsArchery.h"
#include "../NewHorizonsAttackControllers.h"
#include "../NewHorizonsConfluxCombatSpecialties.h"
#include "../NewHorizonsCoordinatedMarks.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
/// Why the server might resolve this volley differently from its plain shots; empty when nothing does.
std::string engagementRangedUnsupported(const CBattleInfoCallback & battle, const Unit & shooter,
	const Unit & target, const BattleAttackInfo & opening)
{
	if(const auto shared = checks::sharedUnsupported(battle, shooter, target, opening); !shared.empty())
		return shared;
	if(shooter.hasBonusOfType(BonusType::SPELL_LIKE_ATTACK))
		return "spell-like shot";
	if(battle.battleHasPendingRangedFollowUp(&shooter))
		return "Master Gunner follow-up";
	if(newHorizonsConfluxCombat::stormHeraldJumps(battle, shooter) > 0)
		return "Storm Herald";
	if(newHorizonsArchery::isOrdinaryPhysicalShooter(&shooter) && !battle.battleMatchOwner(&shooter, &target, true)
		&& newHorizonsArchery::hasRainOfArrows(battle.battleGetOwnerHero(&shooter))
		&& shooter.acquireState()->archeryRainOfArrowsActivationSerial != battle.getBattle()->getActivationSerial())
		return "Rain of Arrows";
	if(newHorizonsAerialSupremacy::prepare(battle, &target, &shooter))
		return "Aerial Supremacy";
	return {};
}
}

Engagement rangedEngagement(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target)
{
	Engagement result{shooter.unitId(), target.unitId(), {shooter.getPosition()}, {}, {}};
	const Blow opening{.actor = shooter.unitId(), .victim = target.unitId(), .ranged = true};
	const auto openingInfo = blowInfo(opening, shooter, target);
	result.unsupported = engagementRangedUnsupported(battle, shooter, target, openingInfo);
	if(result.supported())
	{
		result.afterHit = afterHit::spells(battle, shooter, target, true);
		result.afterHitRanged = true;
		result.unsupported = afterHit::unsupported(battle, result, shooter, target);
	}

	// The server's conditions in doShootActionCore, performOrdinaryRangedRetaliation and the
	// Counterfire reaction of makeAttack, read without consuming anything.
	const bool feathered = newHorizonsCoordinatedMarks::deniesRetaliation(battle, BattleAttackInfo(&shooter, &target, 0, true));
	const bool firstStrike = checks::strikesFirst(target, true, feathered);
	const bool answers = !feathered && target.hasBonusOfType(BonusType::RANGED_RETALIATION)
		&& !shooter.hasBonusOfType(BonusType::BLOCKS_RANGED_RETALIATION)
		&& battle.battleCanShoot(&target, shooter.getPosition());
	const bool counterfire = newHorizonsArchery::canUseCounterfire(battle.battleGetOwnerHero(&target), &target)
		&& battle.battleCanShoot(&target, shooter.getPosition());

	const Blow answer{.actor = target.unitId(), .victim = shooter.unitId(), .role = BlowRole::RANGED_RETALIATION,
		.gate = BlowGate::ALSO_RETALIATION_LEFT, .ranged = true};
	Blow reaction = answer;
	reaction.role = BlowRole::COUNTERFIRE;
	reaction.gate = BlowGate::COUNTERFIRE_UNSPENT;
	const int count = std::max(1, blowCount(battle, shooter, battle.playerToSide(battle.battleGetActionController(&shooter)), true));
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
	if(const int percent = newHorizonsAttackControllers::barrageDamagePercent(battle, shooter); percent != 0)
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
			repeat.damagePercent = percent;
			result.blows.push_back(repeat);
			if(counterfire)
				result.blows.push_back(barrageReaction);
			if(index == 0 && !firstStrike && answers)
				result.blows.push_back(barrageAnswer);
		}
	}
	if(result.supported())
		result.unsupported = afterHit::tooMany(battle, result, shooter, target);
	return result;
}
}

VCMI_LIB_NAMESPACE_END
