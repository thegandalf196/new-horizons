/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementAfterHit.h"
#include "EngagementChecks.h"
#include "EngagementPath.h"
#include "EngagementReactions.h"
#include "EngagementShares.h"

#include "../BattleMeleeApproachQueries.h"
#include "../CBattleInfoCallback.h"
#include "../AttackForecastScope.h"
#include "../CUnitState.h"
#include "../ConsecratedArmsCombat.h"
#include "../NewHorizonsArmorer.h"
#include "../NewHorizonsCoordinatedMarks.h"
#include "../NewHorizonsFrozen.h"
#include "../../bonuses/BonusParameters.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
/// Protect, as makeAttack resolves it for each melee blow in turn: a blow on a ward goes to its
/// protector while the side's Order has interceptions left.
class EngagementProtect
{
	const CBattleInfoCallback & battle;
	std::array<int, 2> used{};

public:
	explicit EngagementProtect(const CBattleInfoCallback & battle) : battle(battle) {}

	/// Where a melee blow of `actor` on `victim` lands; `spend`: the blow is made and takes an interception.
	const Unit & aim(const Unit & actor, const Unit & victim, bool spend = true)
	{
		const auto * target = battle.battleResolveHeroOrderTarget(&actor, &victim, false);
		const auto side = battle.playerToSide(battle.battleGetOwner(&victim));
		if(!target || target == &victim || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER))
			return victim;
		const auto order = battle.battleGetHeroOrderState(side, HeroCommand::PROTECT);
		auto & count = used[static_cast<size_t>(side)];
		if(!order || order->protectInterceptionsConsumed + count >= battle.battleHeroOrderProtectInterceptionLimit(side))
			return victim;
		count += spend ? 1 : 0;
		return *target;
	}

	/// The blow from `actor` on `victim`, redirected as `aim` says.
	Blow blow(Blow made, const Unit & actor, const Unit & victim)
	{
		const auto & target = aim(actor, victim);
		made.victim = target.unitId();
		made.ward = &target == &victim ? 0 : victim.unitId();
		return made;
	}
};

/// The reactions makeAttack strikes before a melee blow of `actor` on `victim`, each where Protect sends it.
void engagementPreempt(const CBattleInfoCallback & battle, EngagementProtect & protect, const Unit & actor,
	const Unit & victim, const Blow & provoking, std::vector<Blow> & blows)
{
	for(const auto & made : reactions::preempts(battle, actor, victim, provoking))
		blows.push_back(protect.blow(made, victim, actor));
}

/// When the defender answers the attacker's melee, as doAttackAction decides from the units as
/// they are: whether it may, which answer needs the side's Armorer Defiant, and the attacker's
/// Fearless Advance.
struct EngagementAnswers
{
	bool firstStrike = false;
	bool strikesFirst = false;
	bool retaliates = false;
	bool firstDefiant = false;
	bool retaliationDefiant = false;
	bool fearless = false;

	EngagementAnswers(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & answerer,
		const BattleAttackInfo & opening, bool answerable)
	{
		using newHorizonsArmorer::DefiantDenialCause;
		const bool feathered = newHorizonsCoordinatedMarks::deniesRetaliation(battle, opening);
		firstStrike = checks::strikesFirst(answerer, false, feathered);
		const int fearlessChance = consecratedArms::fearlessAdvanceChance(attacker);
		fearless = fearlessChance > 0;
		if(!answerable || fearlessChance >= 100)
			return;
		// Defiant lifts the attacker's own retaliation block, or else an Expert Shroud's.
		bool blocked = attacker.hasBonusOfType(BonusType::BLOCKS_RETALIATION);
		const bool innate = battle.battleCanUseDefiant(opening, DefiantDenialCause::INNATE_BLOCK);
		if(innate)
			blocked = battle.battleHasMagicalRetaliationBlock(&attacker);
		strikesFirst = firstStrike && !blocked;
		firstDefiant = innate;
		bool shrouded = battle.battleShroudDeniesRetaliation(opening);
		const bool shroudDefiant = shrouded && !innate && battle.battleCanUseDefiant(opening, DefiantDenialCause::EXPERT_SHROUD);
		shrouded = shrouded && !shroudDefiant;
		retaliates = !firstStrike && !blocked && !feathered && !newHorizonsFrozen::isFrozen(answerer) && !shrouded;
		retaliationDefiant = innate || shroudDefiant;
	}
};
}

Engagement meleeEngagement(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, const Leg & leg,
	BattleSide side)
{
	const AttackForecastScope forecastScope;
	Engagement result{attacker.unitId(), defender.unitId(), leg, {}, {}};
	EngagementProtect protect(battle);
	// The unit the first blow strikes, and so the one that answers it.
	const auto & answerer = protect.aim(attacker, defender, false);
	const Blow opening{.actor = attacker.unitId(), .victim = answerer.unitId(), .actorPos = leg.from,
		.travel = leg.distance, .voluntaryFlight = leg.voluntaryFlight};
	const auto openingInfo = blowInfo(opening, attacker, answerer);
	const auto facts = checks::pairFacts(battle, attacker, defender, false);
	result.unsupported = facts.unsupported;
	if(result.supported() && &answerer != &defender)
		result.unsupported = checks::pairFacts(battle, attacker, answerer, false).unsupported;
	// The Overwatch shots and obstacles the attacker meets on its way come first.
	if(result.supported())
		result.unsupported = path::describe(battle, attacker, result);
	result.afterHit = facts.afterHit;
	result.afterHitRanged = false;
	result.relentlessTarget = answerer.unitId();
	result.relentlessPercent = battle.battleGetRelentlessAssaultDamagePercent(&attacker, &answerer);

	// The server's conditions in doAttackAction, read without consuming anything. Like the
	// server, they judge the reach against the unit attacked, not a protector answering for it.
	const auto from = leg.from.isValid() ? leg.from : attacker.getPosition();
	const bool longWeapon = battleMeleeApproach::isLongWeaponAttack(battle, &attacker, &defender, from, BattleHex::INVALID);
	const bool longReach = !battle.isMeleeAttackPossible(&attacker, &defender, from)
		&& battle.isMeleeAttackPossibleWithLongReach(&attacker, &defender, from);
	const EngagementAnswers answers(battle, attacker, answerer, openingInfo, !attacker.isInvincible() && !longWeapon && !longReach);

	const Blow answer{.actor = answerer.unitId(), .victim = attacker.unitId(), .role = BlowRole::FIRST_STRIKE,
		.gate = BlowGate::ALSO_RETALIATION_LEFT, .victimPos = leg.from, .defiant = answers.firstDefiant,
		.fearless = answers.fearless};
	const auto strike = [&](const Blow & made)
	{
		const auto * actor = made.actor == attacker.unitId() ? &attacker : &answerer;
		const auto & victim = protect.aim(*actor, actor == &attacker ? defender : attacker, false);
		engagementPreempt(battle, protect, *actor, victim, made, result.blows);
		result.blows.push_back(protect.blow(made, *actor, actor == &attacker ? defender : attacker));
	};
	if(answers.strikesFirst)
		strike(answer);
	if(side == BattleSide::NONE)
		side = battle.playerToSide(battle.battleGetActionController(&attacker));
	const int count = std::max(1, blowCount(battle, attacker, side, false));
	for(int index = 0; index < count; ++index)
	{
		Blow blow = opening;
		blow.index = index;
		if(index > 0)
			blow.travel = blow.voluntaryFlight = 0;
		strike(blow);
		if(index == 0 && answers.retaliates)
		{
			Blow retaliation = answer;
			retaliation.role = BlowRole::RETALIATION;
			retaliation.travel = leg.distance;
			retaliation.defiant = answers.retaliationDefiant;
			strike(retaliation);
		}
	}
	// Ferocity: once the blows have killed enough of the defender, the attacker strikes again.
	if(const auto ferocity = attacker.getBonus(Selector::type()(BonusType::FEROCITY)))
	{
		Blow extra = opening;
		extra.travel = extra.voluntaryFlight = 0;
		extra.kills = ferocity->parameters ? ferocity->parameters->toNumber() : 1;
		extra.ferocity = true;
		for(int added = 0; added < attacker.valOfBonuses(BonusType::FEROCITY); ++added)
		{
			extra.index = count + added;
			strike(extra);
		}
	}
	if(result.supported())
		result.unsupported = afterHit::tooMany(battle, result, attacker, defender);
	if(result.supported())
		result.shares = shares::describe(battle, result, attacker, defender);
	if(result.supported())
		result.unsupported = checks::reactions(battle, result);
	if(result.supported())
		result.unsupported = checks::orders(battle, result);
	return result;
}
}

VCMI_LIB_NAMESPACE_END
