/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Engagement.h"
#include "EngagementAfterHit.h"
#include "EngagementCache.h"
#include "EngagementUnit.h"
#include "EngagementWalkParts.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsArmorer.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsOffense.h"
#include "../NewHorizonsParalyzingGaze.h"
#include "../UnitShieldState.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::walking
{
int64_t engagementPick(const DamageRange & range, Roll roll, bool attackersBlow)
{
	if(roll == Roll::MID)
		return std::midpoint(range.min, range.max);
	return (roll == Roll::HIGH) == attackersBlow ? range.max : range.min;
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
	if(!spent.landing && std::ranges::none_of(engagement.afterHit[attackersBlow ? 0 : 1], &AfterHitSpell::certain)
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
	(attackersBlow ? outcome.dealt : outcome.taken) += healthBefore - victimUnit.state().getAvailableHealth();
	(attackersBlow ? outcome.killed : outcome.lost) += countBefore - victimUnit.state().getCount();
}

/// Strikes one admitted blow on the walked units and returns what it did.
BlowOutcome engagementStrike(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow, WalkedUnit & actorUnit,
	WalkedUnit & victimUnit, Roll roll, bool chances, bool attackersBlow, EngagementSpent & spent, Outcome & outcome)
{
	auto & actor = actorUnit.state();
	auto & victim = victimUnit.state();
	if(blow.role == BlowRole::COUNTERFIRE)
		actor.archeryCounterfireRound = battle.battleGetRound();
	auto info = blowInfo(blow, actor, victim);
	const auto favoured = chances && roll != Roll::MID ? std::optional((roll == Roll::HIGH) == attackersBlow) : std::nullopt;
	engagementChances(battle, blow, actor, victim, favoured, spent.fortune, info);
	if(std::exchange(spent.jumping, false))
		info.sampledBaseDamage = engagementPick(battle.battleAttackBaseDamageRange(info), roll, attackersBlow);
	BlowOutcome result{blow, battle.calculateDmgRange(info)};
	result.lucky = info.luckyStrike;
	result.unlucky = info.unluckyStrike;
	result.doubled = info.deathBlow || info.doubleDamage;
	const auto consumed = engagementConsumed(battle, info, victim);
	const auto countBefore = victim.getCount();
	const auto healthBefore = victim.getAvailableHealth();
	auto struck = engagementPick(result.range.damage, roll, attackersBlow);
	const auto stand = engagementLastStand(battle, info, victim, struck, spent.lastStand);
	if(stand)
		struck = *stand;
	victim.damage(struck);
	// What the victim lost: a clone vanishes whole, whatever the blow's amount.
	result.damage = healthBefore - victim.getAvailableHealth();
	result.kills = countBefore - victim.getCount();
	spent.struck = {info.luckyStrike, info.unluckyStrike, info.deathBlow, info.doubleDamage, info.sampledBaseDamage,
		!victim.alive()};
	spent.previousDamage = result.damage;
	if(attackersBlow)
		spent.shotKills += result.kills;
	spent.provokerFrozen = consumed.frozen;
	// No Quarter takes the remaining retaliations of a stack it leaves badly hurt.
	if(victim.alive() && battle.battleCanTriggerNoQuarter(info)
		&& newHorizonsOffense::belowNoQuarterThreshold(victim.getAvailableHealth(), battle::getMaximumHealth(victim))
		&& !engagementDefiant(battle, victim, battle.battleCanUseDefiant(info, newHorizonsArmorer::DefiantDenialCause::NO_QUARTER), spent))
		spent.answersLost[attackersBlow ? 1 : 0] = true;
	if(consumed.bastion)
		victim.armorerBastionRound = battle.battleGetRound();
	if(stand)
		victim.armorerLastStandDefending = true;
	if(result.damage > 0 && newHorizonsParalyzingGaze::qualifiesAttack(battle, &actor, &victim, blow.ranged, info.physicalDamage, false)
		&& !std::exchange(spent.gaze[attackersBlow ? 1 : 0], true))
		victimUnit.add(newHorizonsParalyzingGaze::marker());
	// Counterfire is a reaction shot, not a retaliation: it spends a shot but no retaliation.
	actor.afterAttack(blow.ranged, blow.role != BlowRole::PRIMARY && blow.role != BlowRole::COUNTERFIRE,
		newHorizonsCombatSkills::isPhysicalAttackDamage(&actor, blow.ranged));
	engagementEndEffects(blow, actorUnit, victimUnit, consumed.shatter, result.damage > 0);
	engagementAfterHit(battle, engagement, blow, info, actorUnit, victimUnit, consumed.frozen, attackersBlow, spent, outcome);
	// Last Stand on the attacker, after an answer, ends its activation: no blow follows.
	spent.ended = spent.ended || (stand && !attackersBlow);
	return result;
}

cache::UnitFacts engagementFacts(const CBattleInfoCallback & battle, const Unit & unit)
{
	return cache::unit(battle, unit, [&unit]
	{
		return cache::UnitFacts{WalkedUnit::holdsEndable(unit), newHorizonsParalyzingGaze::pending(unit).has_value()};
	});
}
}

namespace battle::engagement
{
Outcome walk(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender, Roll roll, bool chances, std::optional<uint32_t> landing)
{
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
	for(int index = 0; index < static_cast<int>(engagement.blows.size()); ++index)
	{
		const auto & blow = engagement.blows[index];
		const bool attackersBlow = blow.actor == engagement.attacker;
		auto & actorUnit = attackersBlow ? walkedAttacker : walkedDefender;
		auto & victimUnit = attackersBlow ? walkedDefender : walkedAttacker;
		// Last Stand on the attacker ends its own blows; an answer already provoked still comes.
		if(spent.ended && attackersBlow)
			continue;
		if(!engagementAdmits(battle, blow, actorUnit, victimUnit, attackersBlow, spent, outcome.killed))
			continue;
		spent.jumping = std::ranges::any_of(engagement.shares, [index](const Share & share)
		{
			return share.kind == ShareKind::JUMP && share.ofBlow == index;
		});
		auto result = engagementStrike(battle, engagement, blow, actorUnit, victimUnit, roll, chances, attackersBlow, spent, outcome);
		(attackersBlow ? outcome.dealt : outcome.taken) += result.damage;
		(attackersBlow ? outcome.killed : outcome.lost) += result.kills;
		outcome.blows.push_back(std::move(result));
		if(!engagement.shares.empty())
			engagementShares(battle, party, index, roll, chances, spent, outcome);
	}
	for(const auto & share : engagement.shares)
		if(share.kind == ShareKind::RAIN)
			engagementRain(battle, party, share, outcome);
	return outcome;
}
}

VCMI_LIB_NAMESPACE_END
