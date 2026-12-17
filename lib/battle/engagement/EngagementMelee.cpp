/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementAfterHit.h"
#include "EngagementChecks.h"
#include "EngagementShares.h"

#include "../BattleMeleeApproachQueries.h"
#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../ConsecratedArmsCombat.h"
#include "../NewHorizonsBattlecraft.h"
#include "../NewHorizonsBulwark.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsCoordinatedMarks.h"
#include "../NewHorizonsFrozen.h"
#include "../CObstacleInstance.h"
#include "../../bonuses/BonusParameters.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
/// Damage the attacker may take while it moves into place: overwatch reactions and
/// obstacles that act on the hexes it passes.
std::string engagementMoveUnsupported(const CBattleInfoCallback & battle, const Unit & attacker, BattleHex from)
{
	const auto start = attacker.getPosition();
	if(!from.isValid() || !start.isValid() || from == start)
		return {};
	if(!battle.battleGetOverwatchReactors(&attacker, start, from).empty())
		return "Overwatch";
	const auto obstacles = battle.battleGetAllObstacles();
	if(std::ranges::none_of(obstacles, [](const auto & obstacle) { return obstacle->triggersEffects(); }))
		return {};
	auto passed = battle.getPath(start, from, &attacker).first;
	passed.insert(from);
	if(const auto tail = attacker.occupiedHex(from); tail.isValid())
		passed.insert(tail);
	for(const auto & hex : passed)
		for(const auto & obstacle : battle.battleGetAllObstaclesOnPos(hex, false))
			if(obstacle->triggersEffects())
				return "an obstacle on the path";
	return {};
}

/// Why the server might strike this melee attack differently from its plain blows; empty when nothing does.
std::string engagementMeleeUnsupported(const CBattleInfoCallback & battle, const Unit & attacker,
	const Unit & defender, const BattleAttackInfo & opening, const cache::PairFacts & facts)
{
	if(const auto shared = checks::sharedUnsupported(battle, opening, facts); !shared.empty())
		return shared;
	if(battle.battleHasPendingDreadCavalry(&attacker) || battle.battleGetDreadCavalryDamagePercent(&attacker) != 100)
		return "Dread Cavalry";
	if(battle.battleResolveHeroOrderTarget(&attacker, &defender, false) != &defender)
		return "Protect redirect";
	if(battle.battleCanTriggerHeroOrderBrace(&attacker, &defender, opening.chargeDistance, false, false))
		return "Brace";
	if(newHorizonsCombatSkills::isPhysicalCreatureAttack(&attacker, true) && battle.battleMatchOwner(&attacker, &defender, false)
		&& newHorizonsBattlecraft::preemptiveStrikeDamagePercent(battle.battleGetOwnerHero(&defender), &defender,
			battle.battleGetRound()) > 0)
		return "Battlecraft pre-emptive strike";
	if(defender.defended() && newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&defender)
		&& !defender.acquireState()->bulwarkPreemptiveUsed)
	{
		const auto * hero = battle.battleGetOwnerHero(&defender);
		if(newHorizonsBulwark::preemptivePercent(newHorizonsBulwark::rank(hero), newHorizonsBulwark::hasBogAmbush(hero)) > 0)
			return "Bulwark pre-emptive strike";
	}
	if(consecratedArms::fearlessAdvanceChance(attacker) > 0)
		return "Fearless Advance";
	return engagementMoveUnsupported(battle, attacker, opening.attackerPos);
}
}

Engagement meleeEngagement(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, const Leg & leg)
{
	Engagement result{attacker.unitId(), defender.unitId(), leg, {}, {}};
	const Blow opening{.actor = attacker.unitId(), .victim = defender.unitId(), .actorPos = leg.from,
		.travel = leg.distance, .voluntaryFlight = leg.voluntaryFlight};
	const auto openingInfo = blowInfo(opening, attacker, defender);
	const auto facts = checks::pairFacts(battle, attacker, defender, false);
	result.unsupported = engagementMeleeUnsupported(battle, attacker, defender, openingInfo, facts);
	result.afterHit = facts.afterHit;
	result.afterHitRanged = false;

	// The server's conditions in doAttackAction, read without consuming anything.
	const auto from = leg.from.isValid() ? leg.from : attacker.getPosition();
	const bool longWeapon = battleMeleeApproach::isLongWeaponAttack(battle, &attacker, &defender, from, BattleHex::INVALID);
	const bool longReach = !battle.isMeleeAttackPossible(&attacker, &defender, from)
		&& battle.isMeleeAttackPossibleWithLongReach(&attacker, &defender, from);
	const bool answerable = !attacker.isInvincible() && !longWeapon && !longReach;
	const bool blocked = attacker.hasBonusOfType(BonusType::BLOCKS_RETALIATION);
	const bool feathered = newHorizonsCoordinatedMarks::deniesRetaliation(battle, openingInfo);
	const bool firstStrike = checks::strikesFirst(defender, false, feathered);

	const Blow answer{.actor = defender.unitId(), .victim = attacker.unitId(), .role = BlowRole::FIRST_STRIKE,
		.gate = BlowGate::ALSO_RETALIATION_LEFT, .victimPos = leg.from};
	if(firstStrike && answerable && !blocked)
		result.blows.push_back(answer);
	const int count = std::max(1, blowCount(battle, attacker, battle.playerToSide(battle.battleGetActionController(&attacker)), false));
	for(int index = 0; index < count; ++index)
	{
		Blow blow = opening;
		blow.index = index;
		if(index > 0)
			blow.travel = blow.voluntaryFlight = 0;
		result.blows.push_back(blow);
		if(index == 0 && !firstStrike && answerable && !blocked && !feathered && !newHorizonsFrozen::isFrozen(defender)
			&& !battle.battleShroudDeniesRetaliation(openingInfo))
		{
			Blow retaliation = answer;
			retaliation.role = BlowRole::RETALIATION;
			retaliation.travel = leg.distance;
			result.blows.push_back(retaliation);
		}
	}
	// Ferocity: once the blows have killed enough of the defender, the attacker strikes again.
	if(const auto ferocity = attacker.getBonus(Selector::type()(BonusType::FEROCITY)))
	{
		Blow extra = opening;
		extra.travel = extra.voluntaryFlight = 0;
		extra.kills = ferocity->parameters ? ferocity->parameters->toNumber() : 1;
		for(int added = 0; added < attacker.valOfBonuses(BonusType::FEROCITY); ++added)
		{
			extra.index = count + added;
			result.blows.push_back(extra);
		}
	}
	if(result.supported())
		result.unsupported = afterHit::tooMany(battle, result, attacker, defender);
	if(result.supported())
		result.shares = shares::describe(battle, result, attacker, defender);
	return result;
}
}

VCMI_LIB_NAMESPACE_END
