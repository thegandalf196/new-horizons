/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Engagement.h"

#include "../BattleMeleeApproachQueries.h"
#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../ConsecratedArmsCombat.h"
#include "../NewHorizonsArmorer.h"
#include "../NewHorizonsBattlecraft.h"
#include "../NewHorizonsBulwark.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsCoordinatedMarks.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsParalyzingGaze.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
/// Why the server might strike this attack differently from the plain blows below;
/// empty when nothing does.
std::string engagementMeleeUnsupported(const CBattleInfoCallback & battle, const Unit & attacker,
	const Unit & defender, const BattleAttackInfo & opening)
{
	using newHorizonsArmorer::DefiantDenialCause;
	if(!newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&attacker))
		return "not an ordinary creature attacker";
	if(battle.battleHasPendingDreadCavalry(&attacker) || battle.battleGetDreadCavalryDamagePercent(&attacker) != 100)
		return "Dread Cavalry";
	if(battle.battleResolveHeroOrderTarget(&attacker, &defender, false) != &defender)
		return "Protect redirect";
	if(attacker.hasBonusOfType(BonusType::FEROCITY))
		return "Ferocity";
	if(attacker.hasBonusOfType(BonusType::SPELL_BEFORE_ATTACK))
		return "spell before attack";
	if(battle.battleGetRelentlessAssaultDamagePercent(&attacker, &defender) > 0)
		return "Relentless Assault";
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
	// Retaliation that a consuming or random call may still deny.
	if(battle.battleCanUseDefiant(opening, DefiantDenialCause::INNATE_BLOCK)
		|| battle.battleCanUseDefiant(opening, DefiantDenialCause::EXPERT_SHROUD))
		return "Defiant";
	if(consecratedArms::fearlessAdvanceChance(attacker) > 0)
		return "Fearless Advance";
	if(newHorizonsParalyzingGaze::canConsume(defender))
		return "Paralyzing Gaze";
	return {};
}
}

int meleeBlowCount(const CBattleInfoCallback & battle, const Unit & attacker, BattleSide side)
{
	int blows = attacker.getTotalAttacks(false);
	if(const auto * hero = battle.battleGetFightingHero(side))
		blows += hero->valOfBonuses(BonusType::HERO_GRANTS_ATTACKS, BonusSubtypeID(attacker.creatureId()));
	return blows;
}

Engagement meleeEngagement(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, const Leg & leg)
{
	Engagement result{attacker.unitId(), defender.unitId(), leg, {}, {}};
	const Blow opening{.actor = attacker.unitId(), .victim = defender.unitId(), .actorPos = leg.from,
		.travel = leg.distance, .voluntaryFlight = leg.voluntaryFlight};
	const auto openingInfo = blowInfo(opening, attacker, defender);
	result.unsupported = engagementMeleeUnsupported(battle, attacker, defender, openingInfo);

	// The server's conditions in doAttackAction, read without consuming anything.
	const auto from = leg.from.isValid() ? leg.from : attacker.getPosition();
	const bool longWeapon = battleMeleeApproach::isLongWeaponAttack(battle, &attacker, &defender, from, BattleHex::INVALID);
	const bool longReach = !battle.isMeleeAttackPossible(&attacker, &defender, from)
		&& battle.isMeleeAttackPossibleWithLongReach(&attacker, &defender, from);
	const bool answerable = !attacker.isInvincible() && !longWeapon && !longReach;
	const bool blocked = attacker.hasBonusOfType(BonusType::BLOCKS_RETALIATION);
	const bool feathered = newHorizonsCoordinatedMarks::deniesRetaliation(battle, openingInfo);
	static const auto firstStrikeSelector = Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeAll)
		.Or(Selector::typeSubtype(BonusType::FIRST_STRIKE, BonusCustomSubtype::damageTypeMelee));
	const bool firstStrike = defender.hasBonus(firstStrikeSelector) && !defender.hasBonusOfType(BonusType::NOT_ACTIVE) && !feathered;

	const Blow answer{.actor = defender.unitId(), .victim = attacker.unitId(), .role = BlowRole::FIRST_STRIKE,
		.gate = BlowGate::ALSO_RETALIATION_LEFT, .victimPos = leg.from};
	if(firstStrike && answerable && !blocked)
		result.blows.push_back(answer);
	const int count = std::max(1, meleeBlowCount(battle, attacker, battle.playerToSide(battle.battleGetActionController(&attacker))));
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
	return result;
}
}

VCMI_LIB_NAMESPACE_END
