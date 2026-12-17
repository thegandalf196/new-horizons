/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Engagement.h"
#include "EngagementAfterHit.h"
#include "EngagementCache.h"
#include "EngagementReactions.h"
#include "EngagementUnit.h"
#include "EngagementWalkParts.h"

#include "../CBattleInfoCallback.h"
#include "../AttackForecastScope.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsArmorer.h"
#include "../NewHorizonsBulwark.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsOffense.h"
#include "../NewHorizonsParalyzingGaze.h"
#include "../ObstacleTriggerQueries.h"
#include "../CObstacleInstance.h"
#include "../UnitShieldState.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::walking
{
bool engagementHigh(Roll roll, bool attackersBlow)
{
	switch(roll)
	{
		case Roll::BOTH_LOW:
			return false;
		case Roll::BOTH_HIGH:
			return true;
		default:
			return (roll == Roll::HIGH) == attackersBlow;
	}
}

std::optional<bool> engagementFavoured(Roll roll, bool chances, bool attackersBlow)
{
	return chances && roll != Roll::MID ? std::optional(engagementHigh(roll, attackersBlow)) : std::nullopt;
}

int64_t engagementPick(const DamageRange & range, Roll roll, bool attackersBlow)
{
	if(roll == Roll::MID)
		return std::midpoint(range.min, range.max);
	return engagementHigh(roll, attackersBlow) ? range.max : range.min;
}

/// The server's conditions for a blow, judged on the units as they are at that moment.
bool engagementGateHolds(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, int64_t previousDamage, bool answersLost, int64_t killed)
{
	if(!actor.alive() || !victim.alive() || (blow.ranged && !actor.shots.canUse()) || killed < blow.kills)
		return false;
	switch(blow.gate)
	{
		case BlowGate::ALSO_RETALIATION_LEFT:
			return actor.ableToRetaliate() && !answersLost;
		case BlowGate::COUNTERFIRE_UNSPENT:
			return previousDamage > 0 && actor.archeryCounterfireRound != battle.battleGetRound();
		default:
			return true;
	}
}

std::optional<size_t> engagementSideIndex(BattleSide side)
{
	if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
		return static_cast<size_t>(side);
	return std::nullopt;
}

/// The chance flags the server rolls for a blow (rollAttackFlags), set to the outcome
/// `favoured` asks for: the best for the blow's side, the worst, or (empty) only what
/// is certain.
void engagementChances(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, std::optional<bool> favoured, EngagementFortune & fortune, BattleAttackInfo & info)
{
	const auto controller = engagementSideIndex(battle.playerToSide(battle.battleGetActionController(&actor)));
	const bool certainLuck = controller && fortune.perfectFortune[*controller]
		&& battle.battleCanUsePerfectFortune(&actor, &victim, blow.ranged);
	if(certainLuck)
		fortune.perfectFortune[*controller] = false;
	const auto ownerSide = battle.playerToSide(battle.battleGetOwner(&actor));
	const auto owner = engagementSideIndex(ownerSide);
	const bool physical = newHorizonsCombatSkills::isPhysicalCreatureLuckAttack(&actor,
		newHorizonsCombatSkills::isPhysicalAttackDamage(&actor, blow.ranged));
	LuckStrikesSpent spentLuck;
	if(owner)
	{
		spentLuck.sideStruck = fortune.strikes[*owner].sideStruck;
		spentLuck.unitLucky = fortune.strikes[*owner].unitLucky;
	}
	if(controller)
		spentLuck.sidePhysicalStruck = fortune.strikes[*controller].sidePhysicalStruck;
	// Only a chance walk needs the Luck value; the middle walk strikes what is certain.
	const int luck = favoured ? battle.battleGetAttackLuck(&actor, &victim, blow.ranged, true, spentLuck) : 0;
	const int deathBlowChance = actor.valOfBonuses(BonusType::DOUBLE_DAMAGE_CHANCE);
	const auto * hero = battle.battleGetFightingHero(actor.unitSide());
	const int doubleChance = hero ? hero->valOfBonuses(BonusType::BONUS_DAMAGE_CHANCE, BonusSubtypeID(actor.creatureId())) : 0;
	const bool best = favoured.value_or(false);
	info.luckyStrike = certainLuck || (best && luck > 0);
	info.deathBlow = deathBlowChance >= 100 || (best && deathBlowChance > 0);
	info.doubleDamage = doubleChance >= 100 || (best && doubleChance > 0);
	if(owner)
	{
		fortune.strikes[*owner].sideStruck = true;
		fortune.strikes[*owner].unitLucky = fortune.strikes[*owner].unitLucky || info.luckyStrike;
	}
	if(controller)
		fortune.strikes[*controller].sidePhysicalStruck = fortune.strikes[*controller].sidePhysicalStruck || physical;
	if(certainLuck || !favoured || *favoured || luck >= 0)
		return;
	// Nature's Providence or Second Chance ignores this side's next unlucky strike.
	if(owner && !fortune.negativeLuckIgnored[*owner]
		&& battle.getBattle()->getSylvanLuckState(ownerSide).canIgnoreNegativeLuck(physical))
		fortune.negativeLuckIgnored[*owner] = true;
	else
		info.unluckyStrike = true;
}



EngagementConsumed engagementConsumed(const CBattleInfoCallback & battle, const BattleAttackInfo & info,
	const CUnitState & victim)
{
	EngagementConsumed result;
	result.frozen = newHorizonsFrozen::isFrozen(victim);
	result.shatter = result.frozen && newHorizonsFrozen::qualifiesForShatter(info, battle.getBattle()->getMagicRules());
	result.bastion = newHorizonsCombatSkills::isPhysicalCreatureAttack(info.attacker, info.physicalDamage)
		&& battle.battleHasBastionProtection(&victim);
	return result;
}

/// Armorer Last Stand: a lethal physical hit on an eligible stack leaves one creature at 1 HP,
/// once a battle for each side. Returns the damage the blow then deals.
std::optional<int64_t> engagementLastStand(const CBattleInfoCallback & battle, const BattleAttackInfo & info,
	const CUnitState & victim, int64_t struck, std::array<bool, 2> & spent)
{
	const auto side = battle.playerToSide(battle.battleGetOwner(&victim));
	const auto index = engagementSideIndex(side);
	if(!index || spent[*index] || battle.getBattle()->armorerLastStandUsed(side)
		|| !newHorizonsArmorer::canTriggerLastStand(battle.battleGetOwnerHero(&victim), &victim)
		|| !newHorizonsArmorer::isEligiblePhysicalAttack(info.attacker, info.physicalDamage))
		return std::nullopt;
	const auto preview = previewShieldDamage(victim, struck, DamageProvenance::PHYSICAL_CREATURE);
	if(!preview || preview->healthLoss < victim.getAvailableHealth())
		return std::nullopt;
	const auto result = newHorizonsArmorer::resolveLastStandDamage(struck, struck - preview->postShield, 1,
		victim.getAvailableHealth(), true, false);
	if(!result.triggered)
		return std::nullopt;
	spent[*index] = true;
	return result.damageToApply;
}

/// The effects the server removes once a blow has landed.
void engagementEndEffects(const Blow & blow, WalkedUnit & actor, WalkedUnit & victim, bool shatter, bool hurt)
{
	static const CSelector untilBeingAttacked(Bonus::UntilBeingAttacked);
	static const CSelector untilAttack(Bonus::UntilAttack);
	static const CSelector untilOwnAttack(Bonus::UntilOwnAttack);
	static const CSelector frozenMarker(newHorizonsFrozen::isMarker);
	if(hurt)
		victim.end(untilBeingAttacked);
	actor.end(untilAttack);
	if(blow.role == BlowRole::PRIMARY)
		actor.end(untilOwnAttack);
	if(shatter)
		victim.end(frozenMarker);
}

/// performRelentlessBarrage: it starts after shots that killed, while the shooter can act,
/// and the first repeat the shooter cannot make ends it.
bool engagementBarrageGoesOn(const Blow & blow, const CUnitState & actor, const CUnitState & victim, bool attackersBlow,
	EngagementSpent & spent)
{
	const auto & shooter = attackersBlow ? actor : victim;
	const auto & target = attackersBlow ? victim : actor;
	const bool able = shooter.alive() && target.alive() && shooter.canMove() && shooter.canShoot() && !spent.ended;
	if(!spent.barrage)
		spent.barrage = spent.shotKills > 0 && able;
	if(*spent.barrage && attackersBlow && !able)
		spent.barrage = false;
	return *spent.barrage;
}

/// Armorer Defiant lets `unit` answer despite No Quarter or a Paralyzing Gaze token, once a
/// round for its side: true when it does so now.
bool engagementDefiant(const CBattleInfoCallback & battle, const Unit & unit, bool usable, EngagementSpent & spent)
{
	const auto side = engagementSideIndex(battle.playerToSide(battle.battleGetActionController(&unit)));
	if(!usable || !side || spent.defiant[*side])
		return false;
	spent.defiant[*side] = true;
	return true;
}

/// Whether the server makes `blow` now: its gate, and what the blows before it left.
bool engagementAdmits(const CBattleInfoCallback & battle, const Blow & blow, WalkedUnit & actorUnit,
	WalkedUnit & victimUnit, bool attackersBlow, EngagementSpent & spent, int64_t killed)
{
	auto & actor = actorUnit.state();
	const auto & victim = victimUnit.state();
	// A stack Frozen when struck does not answer in melee, though Shatter thaws it.
	const bool deniedByFrost = std::exchange(spent.provokerFrozen, false) && blow.role == BlowRole::RETALIATION;
	if(deniedByFrost || !engagementGateHolds(battle, blow, actor, victim, std::exchange(spent.previousDamage, 0),
		spent.answersLost[attackersBlow ? 0 : 1], killed))
		return false;
	// An effect a blow left: a Frozen stack makes no blow, a paralysed one no melee blow of its own.
	if(actorUnit.changed() && (newHorizonsFrozen::isFrozen(actor)
		|| (blow.role == BlowRole::PRIMARY && !blow.ranged && actor.hasBonusOfType(BonusType::NOT_ACTIVE))))
		return false;
	if(blow.barrage && !engagementBarrageGoesOn(blow, actor, victim, attackersBlow, spent))
		return false;
	// A Paralyzing Gaze token takes the stack's next answer and the retaliation it would spend.
	auto & gaze = spent.gaze[attackersBlow ? 0 : 1];
	const bool answer = blow.role == BlowRole::RETALIATION || blow.role == BlowRole::FIRST_STRIKE
		|| blow.role == BlowRole::RANGED_RETALIATION;
	if(!answer || !gaze || !actor.ableToRetaliate())
		return true;
	static const CSelector token([](const Bonus * bonus) { return bonus && newHorizonsParalyzingGaze::isMarker(*bonus); });
	const bool defiant = engagementDefiant(battle, actor, battle.battleCanUseGazeDefiant(&victim, &actor, blow.ranged), spent);
	gaze = false;
	actorUnit.remove(token);
	if(defiant)
		return true;
	actorUnit.state().counterAttacks.use();
	return false;
}

/// Plays the after-hit rolls of a blow that landed; those `spent.landing` marks land.
/// What a landed spell's own damage takes counts for the side whose blow it followed.
void engagementAfterHit(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow, const BattleAttackInfo & info,
	WalkedUnit & actorUnit, WalkedUnit & victimUnit, bool frozenBeforeHit, bool attackersBlow, EngagementSpent & spent,
	Outcome & outcome)
{
	// A walk that rolls no chance lands only what is certain.
	const bool pair = victimUnit.state().unitId() == (attackersBlow ? engagement.defender : engagement.attacker);
	if(!spent.landing && pair && std::ranges::none_of(engagement.afterHit[attackersBlow ? 0 : 1], &AfterHitSpell::certain)
		&& newHorizonsFrozen::chancePercent(battle.getBattle()->getMagicRules()) < 100)
		return;
	const auto rolls = afterHit::rolls(battle, engagement, blow, info, actorUnit.state(), victimUnit.state(), frozenBeforeHit);
	const auto countBefore = victimUnit.state().getCount();
	const auto healthBefore = victimUnit.state().getAvailableHealth();
	for(const auto & roll : rolls)
	{
		// attackCasting stops once the victim is dead; a whole chance lands in every walk.
		if(!victimUnit.state().alive())
			break;
		if(!roll.certain)
		{
			if(!spent.landing)
				continue;
			const bool lands = outcome.rolls < 32 && (*spent.landing >> outcome.rolls & 1) != 0;
			++outcome.rolls;
			if(!lands)
				continue;
			outcome.landed.push_back(afterHit::name(roll));
		}
		afterHit::land(battle, roll, actorUnit.state(), victimUnit);
	}
	walkRecord(engagement, outcome, victimUnit.state().unitId(), attackersBlow,
		healthBefore - victimUnit.state().getAvailableHealth(), countBefore - victimUnit.state().getCount());
}

/// Bulwark sends part of what a Defending victim's hit took back at its striker, once the blow's
/// packet is over and before the spells after the attack.
void engagementReflect(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow,
	const BattleAttackInfo & info, CUnitState & actor, const CUnitState & victim, const std::vector<EngagementTarget> & targets,
	bool attackersBlow, Outcome & outcome)
{
	const auto hit = std::ranges::find(targets, victim.unitId(), &EngagementTarget::unit);
	const auto received = hit == targets.end() ? 0 : std::min(hit->damage, hit->healthBefore);
	if(received <= 0 || !actor.alive() || !newHorizonsCombatSkills::isPhysicalCreatureAttack(&actor, info.physicalDamage))
		return;
	int64_t reflected = newHorizonsBulwark::reflectedDamage(received,
		reactions::bulwarkReflection(battle, actor, victim, blow.ranged));
	if(reflected <= 0)
		return;
	const auto countBefore = actor.getCount();
	const auto healthBefore = actor.getAvailableHealth();
	actor.damage(reflected, false, DamageProvenance::PHYSICAL_CREATURE);
	walkRecord(engagement, outcome, actor.unitId(), !attackersBlow, healthBefore - actor.getAvailableHealth(),
		countBefore - actor.getCount());
}

/// Whether `unit` answers in this engagement: what its blow leaves it uses up only an answer.
bool engagementAnswering(const Engagement & engagement, uint32_t unit)
{
	return std::ranges::any_of(engagement.blows, [unit](const Blow & blow) { return blow.actor == unit; });
}

BlowOutcome engagementStrike(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow, int index,
	WalkedUnit & actorUnit, WalkedUnit & victimUnit, Roll roll, bool chances, EngagementSpent & spent, Outcome & outcome)
{
	const auto & engagement = party.engagement;
	const bool attackersBlow = blow.actor == engagement.attacker;
	auto & actor = actorUnit.state();
	auto & victim = victimUnit.state();
	if(blow.role == BlowRole::COUNTERFIRE)
		actor.archeryCounterfireRound = battle.battleGetRound();
	auto info = blowInfo(blow, actor, victim);
	engagementChances(battle, blow, actor, victim, engagementFavoured(roll, chances, attackersBlow), spent.fortune, info);
	// Storm Herald's shot and its jumps share one base roll.
	if(index >= 0 && std::ranges::any_of(engagement.shares, [index](const Share & share)
		{
			return share.kind == ShareKind::JUMP && share.ofBlow == index;
		}))
		info.sampledBaseDamage = engagementPick(battle.battleAttackBaseDamageRange(info), roll, attackersBlow);
	// Relentless Assault adds to the attacker's own blows on the unit they struck first.
	if(attackersBlow && blow.role == BlowRole::PRIMARY && victim.unitId() == engagement.relentlessTarget)
		info.relentlessAssaultDamagePercent = engagement.relentlessPercent;
	spent.targets.clear();
	spent.reactions.clear();
	spent.destroyed.clear();
	if(engagement.coupled)
		engagementCollect(battle, actor, CombatEventType::AFTER_ATTACK, victim.unitId(), spent.reactions);
	auto [result, consumed, stand] = engagementHit(battle, engagement, blow, info, victimUnit, roll, attackersBlow, spent);
	spent.struck = {info.luckyStrike, info.unluckyStrike, info.deathBlow, info.doubleDamage, info.sampledBaseDamage,
		info.relentlessAssaultDamagePercent};
	spent.previousDamage = result.damage;
	if(attackersBlow)
		spent.shotKills += result.kills;
	spent.provokerFrozen = consumed.frozen;
	// The packet's further hits, struck with the actor as it was for its own.
	if(index >= 0)
		engagementShares(battle, party, blow, index, roll, spent, outcome);
	const bool answering = engagementAnswering(engagement, victim.unitId());
	// No Quarter takes the remaining retaliations of a stack it leaves badly hurt.
	if(answering && victim.alive() && battle.battleCanTriggerNoQuarter(info)
		&& newHorizonsOffense::belowNoQuarterThreshold(victim.getAvailableHealth(), battle::getMaximumHealth(victim))
		&& !engagementDefiant(battle, victim, battle.battleCanUseDefiant(info, newHorizonsArmorer::DefiantDenialCause::NO_QUARTER), spent))
		spent.answersLost[attackersBlow ? 1 : 0] = true;
	if(answering && result.damage > 0
		&& newHorizonsParalyzingGaze::qualifiesAttack(battle, &actor, &victim, blow.ranged, info.physicalDamage, false)
		&& !std::exchange(spent.gaze[attackersBlow ? 1 : 0], true))
		victimUnit.add(newHorizonsParalyzingGaze::marker());
	// Counterfire and the pre-emptive strikes are reactions: they spend no retaliation.
	const bool retaliation = blow.role == BlowRole::RETALIATION || blow.role == BlowRole::FIRST_STRIKE
		|| blow.role == BlowRole::RANGED_RETALIATION;
	actor.afterAttack(blow.ranged, retaliation, newHorizonsCombatSkills::isPhysicalAttackDamage(&actor, blow.ranged));
	engagementEndEffects(blow, actorUnit, victimUnit, consumed.shatter, result.damage > 0);
	engagementReflect(battle, engagement, blow, info, actor, victim, spent.targets, attackersBlow, outcome);
	// Cleave's blow casts no spell after the attack.
	if(blow.cleavePercent == 0)
		engagementAfterHit(battle, engagement, blow, info, actorUnit, victimUnit, consumed.frozen, attackersBlow, spent, outcome);
	if(!spent.reactions.empty())
		engagementReact(battle, party, std::exchange(spent.reactions, {}), spent.targets, blow.ranged, roll, chances, outcome);
	// Last Stand on the attacker, after an answer, ends its activation: no blow follows.
	spent.ended = spent.ended || (stand && !attackersBlow);
	return result;
}

/// The unit a blow strikes: Protect's protector, or the ward once the protector is gone.
WalkedUnit * engagementVictim(EngagementParty & party, Blow & blow)
{
	auto * victim = party.get(blow.victim);
	if(!blow.ward || (victim && victim->state().alive()))
		return victim;
	blow.victim = std::exchange(blow.ward, 0);
	return party.get(blow.victim);
}

/// What doAttackAction asks last before an answer: the side's Armorer Defiant for one the
/// attacker's block would deny, then the attacker's Fearless Advance, a chance roll.
bool engagementAnswers(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	EngagementSpent & spent, Outcome & outcome)
{
	if(blow.defiant && !engagementDefiant(battle, actor, true, spent))
		return false;
	if(!blow.fearless || !spent.landing)
		return true;
	const bool prevented = outcome.rolls < 32 && (*spent.landing >> outcome.rolls & 1) != 0;
	++outcome.rolls;
	if(prevented)
		outcome.landed.emplace_back("Fearless Advance");
	return !prevented;
}

bool engagementPreempts(const CBattleInfoCallback & battle, EngagementParty & party, const EngagementPreempts & preempts,
	Roll roll, bool chances, EngagementSpent & spent, Outcome & outcome)
{
	const auto & engagement = party.engagement;
	for(auto [index, blow] : preempts)
	{
		const bool attackersBlow = blow.actor == engagement.attacker;
		auto * actorUnit = party.get(blow.actor);
		auto * victimUnit = engagementVictim(party, blow);
		if(!actorUnit || !victimUnit)
			continue;
		auto & actor = actorUnit->state();
		const auto & victim = victimUnit->state();
		const bool unspent = blow.preempt == Preempt::BATTLECRAFT ? reactions::battlecraftPreemptive(battle, victim, actor) > 0
			: blow.preempt != Preempt::BULWARK || reactions::bulwarkPreemptive(battle, victim, actor) > 0;
		if(!unspent || !actor.alive() || !victim.alive() || newHorizonsFrozen::isFrozen(actor))
			continue;
		if(blow.preempt == Preempt::BATTLECRAFT)
			actor.battlecraftPreemptiveStrikeRound = battle.battleGetRound();
		if(blow.preempt == Preempt::BULWARK)
			actor.bulwarkPreemptiveUsed = true;
		auto result = engagementStrike(battle, party, blow, index, *actorUnit, *victimUnit, roll, chances, spent, outcome);
		walkRecord(engagement, outcome, blow.victim, attackersBlow, result.damage, result.kills);
		outcome.blows.push_back(std::move(result));
		if(!victimUnit->state().alive() || !actor.alive() || spent.ended)
			return false;
	}
	return true;
}

/// The attacker's way to its attack hex, pause by pause as moveStack resolves it: the Overwatch
/// shots, then the obstacles under the mover. False: the move ends there, and the attack with it.
bool engagementPath(const CBattleInfoCallback & battle, const Engagement & engagement, EngagementParty & party, Roll roll,
	bool chances, EngagementSpent & spent, Outcome & outcome)
{
	auto * mover = party.get(engagement.attacker);
	for(int step = 0; mover && step < static_cast<int>(engagement.leg.path.size()); ++step)
	{
		for(int index = 0; index < static_cast<int>(engagement.blows.size()); ++index)
		{
			const auto & blow = engagement.blows[index];
			auto * shooter = blow.role == BlowRole::OVERWATCH && blow.pathStep == step ? party.get(blow.actor) : nullptr;
			if(!shooter || !engagementGateHolds(battle, blow, shooter->state(), mover->state(), 0, false, 0))
				continue;
			auto result = engagementStrike(battle, party, blow, index, *shooter, *mover, roll, chances, spent, outcome);
			walkRecord(engagement, outcome, blow.victim, false, result.damage, result.kills);
			outcome.blows.push_back(std::move(result));
		}
		bool stops = false;
		for(const auto & hazard : engagement.leg.hazards)
		{
			const auto obstacle = hazard.step == step ? battle.battleGetObstacleByID(hazard.obstacle) : nullptr;
			const auto * spell = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());
			if(spell && mover->state().alive())
			{
				auto & state = mover->state();
				const auto count = state.getCount();
				const auto damage = obstacleTriggers::strike(battle, state, *spell);
				walkRecord(engagement, outcome, state.unitId(), false, damage, count - state.getCount());
			}
			stops = stops || (hazard.step == step && hazard.stops);
		}
		if(stops || !mover->state().alive())
			return false;
	}
	spent.previousDamage = 0;
	spent.provokerFrozen = false;
	return true;
}

cache::UnitFacts engagementFacts(const CBattleInfoCallback & battle, const Unit & unit)
{
	return cache::unit(battle, unit, [&battle, &unit]
	{
		auto reactions = events::survey(battle, unit);
		return cache::UnitFacts{WalkedUnit::holdsEndable(unit), newHorizonsParalyzingGaze::pending(unit).has_value(),
			reactions.followed, std::move(reactions.unfollowed)};
	});
}
}

namespace battle::engagement
{
Outcome walk(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender, Roll roll, bool chances, std::optional<uint32_t> landing)
{
	const AttackForecastScope forecastScope;
	using namespace walking;
	const auto attackerFacts = engagementFacts(battle, attacker);
	const auto defenderFacts = engagementFacts(battle, defender);
	Outcome outcome;
	WalkedUnit walkedAttacker(attacker, attackerFacts.endable);
	WalkedUnit walkedDefender(defender, defenderFacts.endable);
	EngagementParty party(battle, engagement, walkedAttacker, walkedDefender);
	EngagementSpent spent;
	spent.landing = landing;
	spent.gaze = {attackerFacts.gaze, defenderFacts.gaze};
	if(!engagementPath(battle, engagement, party, roll, chances, spent, outcome))
		return outcome;
	EngagementPreempts preempting; ///< the pre-emptive strikes waiting for the blow they answer
	for(int index = 0; index < static_cast<int>(engagement.blows.size()); ++index)
	{
		auto blow = engagement.blows[index];
		if(blow.role == BlowRole::OVERWATCH)
			continue;
		if(blow.role == BlowRole::PREEMPTIVE)
		{
			preempting.emplace_back(index, blow);
			continue;
		}
		auto preempts = std::exchange(preempting, {});
		const bool attackersBlow = blow.actor == engagement.attacker;
		auto * actorUnit = party.get(blow.actor);
		const auto ward = blow.ward;
		auto * victimUnit = engagementVictim(party, blow);
		// Last Stand on the attacker ends its own blows; an answer already provoked still comes.
		if((spent.ended && attackersBlow) || !actorUnit || !victimUnit
			|| !engagementAdmits(battle, blow, *actorUnit, *victimUnit, attackersBlow, spent, outcome.killed)
			|| !engagementAnswers(battle, blow, actorUnit->state(), spent, outcome))
			continue;
		// Once the protector is gone, the blow is the ward's to answer.
		if(ward && blow.victim == ward)
		{
			preempts.clear();
			for(const auto & preempt : reactions::preempts(battle, actorUnit->state(), victimUnit->state(), blow))
				preempts.emplace_back(-1, preempt);
		}
		if(!engagementPreempts(battle, party, preempts, roll, chances, spent, outcome)
			|| !actorUnit->state().alive() || !victimUnit->state().alive() || (spent.ended && attackersBlow))
			continue;
		auto result = engagementStrike(battle, party, blow, index, *actorUnit, *victimUnit, roll, chances, spent, outcome);
		walkRecord(engagement, outcome, blow.victim, attackersBlow, result.damage, result.kills);
		outcome.blows.push_back(std::move(result));
		if(std::ranges::any_of(engagement.shares, [index](const Share & share)
			{
				return share.kind == ShareKind::CLEAVE && share.ofBlow == index;
			}))
			engagementCleave(battle, party, blow, roll, chances, spent, outcome);
	}
	for(const auto & share : engagement.shares)
		if(share.kind == ShareKind::RAIN)
			engagementRain(battle, party, share, outcome);
	return outcome;
}
}

VCMI_LIB_NAMESPACE_END
