/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementWalkParts.h"

#include "../BattleAttackInfo.h"
#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../ConsecratedArms.h"
#include "../HealingReceipt.h"
#include "../IBattleState.h"
#include "EngagementReactions.h"
#include "../NewHorizonsArmorer.h"
#include "../NewHorizonsBulwark.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsOffense.h"
#include "../NewHorizonsPetrifyingBlood.h"
#include "../NewHorizonsSerpentsEmbrace.h"
#include "../NewHorizonsSoulHarvest.h"
#include "../NewHorizonsTentRiders.h"
#include "../SylvanLuckState.h"
#include "../../spells/NewHorizonsDivineRetribution.h"
#include "../../GameLibrary.h"
#include "../../IGameSettings.h"
#include "../NewHorizonsShroud.h"
#include "../StackEffectRemoval.h"
#include "../NewHorizonsCartEffects.h"
#include "../NewHorizonsFocusMagic.h"
#include "../NewHorizonsStrongholdCombatSpecialties.h"
#include "../StrikeAftermath.h"
#include "../StrongholdArmyCasualties.h"
#include "../../CCreatureHandler.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"

VCMI_LIB_NAMESPACE_BEGIN

/// What a landed blow changes on the units a walk plays, through the strikeAftermath family the
/// server's makeAttack also uses, so the next blow meets the units as the server leaves them.
namespace battle::engagement::walking
{
namespace
{
/// What the landed packet sets on its striker (strikeAftermath::attackerFields), and Suppression's
/// mark on the unit it picks.
void engagementAttackerFields(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow,
	const BattleAttackInfo & info, WalkedUnit & actorUnit, WalkedUnit & victimUnit, const EngagementSpent & spent)
{
	auto & actor = actorUnit.state();
	auto & victim = victimUnit.state();
	const bool answer = blow.role != BlowRole::PRIMARY;
	std::vector<strikeAftermath::Hit> landed;
	for(const auto & target : spent.targets)
		landed.push_back({target.unit, target.damage});
	const auto [suppressed, mireGrip] = strikeAftermath::attackerFields(battle, actor, actor,
		{.ranged = blow.ranged, .counter = answer, .retaliation = answer, .counterfire = blow.role == BlowRole::COUNTERFIRE,
			.overwatch = blow.role == BlowRole::OVERWATCH, .brace = blow.preempt == Preempt::BRACE,
			.bulwarkPreemptive = blow.preempt == Preempt::BULWARK, .cleaveFollowup = blow.cleavePercent > 0,
			.lucky = info.luckyStrike, .spellLike = blow.ranged && actor.hasBonusOfType(BonusType::SPELL_LIKE_ATTACK),
			.rainOfArrows = std::ranges::any_of(party.engagement.shares, [](const Share & share)
			{
				return share.kind == ShareKind::RAIN;
			}),
			// The attack a walk forecasts is its attacker's own activation.
			.activeUnit = party.engagement.attacker},
		landed);
	// The effects the server sends once the packet is over: the Shroud's on a flank, Mire Grip's,
	// then Suppression's.
	const bool counter = answer && blow.preempt != Preempt::BRACE && blow.preemptivePercent <= 0;
	const auto flank = strikeAftermath::flankEffects(battle, actor, victim, info.chargeDistance, blow.ranged, counter);
	if(flank.ambusher)
		actorUnit.add(newHorizonsShroud::ambusherSpentMarker());
	if(flank.shadowAssault)
		victimUnit.add(newHorizonsShroud::shadowAssaultSpentMarker(flank.side));
	if(flank.evasiveShroud && actor.alive())
	{
		static const CSelector evasive([](const Bonus * bonus) { return newHorizonsShroud::isEvasiveShroudProtection(bonus); });
		actorUnit.remove(evasive);
		actorUnit.add(newHorizonsShroud::evasiveShroudProtection());
	}
	if(flank.noEscape && victim.alive())
	{
		static const CSelector slowed([](const Bonus * bonus) { return newHorizonsShroud::isNoEscapeSpeedPenalty(bonus); });
		victimUnit.remove(slowed);
		victimUnit.add(newHorizonsShroud::noEscapeSpeedPenalty());
	}
	if(mireGrip && actor.alive())
		actorUnit.add(strikeAftermath::mireGripSlow());
	const auto tides = strikeAftermath::tideDebuffs(battle, actor, &victim, landed, !blow.ranged, answer,
		[&party](uint32_t unit) -> const battle::Unit *
		{
			auto * walked = party.get(unit);
			return walked && walked->state().alive() ? &walked->state() : nullptr;
		});
	for(const auto & debuff : tides)
		for(const auto & bonus : debuff.bonuses)
			party.get(debuff.unit)->add(bonus);
	auto * marked = suppressed ? party.get(*suppressed) : nullptr;
	if(marked && marked->state().alive())
		marked->add(strikeAftermath::suppressionSlow());
}

/// An effect packet's removals, then its additions, on a unit the walk plays.
void engagementApplyPlan(WalkedUnit & unit, const newHorizonsOrdinaryStrike::EffectPlan & plan)
{
	for(const auto & removed : plan.remove)
		unit.remove(CSelector([removed](const Bonus * held) { return battle::matchesStackEffectRemoval(removed, *held); }));
	for(const auto & added : plan.add)
		unit.add(added);
}

/// strikeAftermath::primaryPlans on the units the walk plays: the specialty events, the ordinary
/// strike and the marks the server's primary aftermath sends after each packet.
void engagementPrimaryPlans(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow,
	const BattleAttackInfo & info, int64_t temporaryBefore, EngagementSpent & spent)
{
	// preparePrimaryStrikeAftermath's view of the blow: every answer is a retaliation, and the
	// reactions and follow-ups are secondary.
	auto attack = info;
	attack.retaliation = blow.role != BlowRole::PRIMARY;
	attack.secondaryAttack = blow.cleavePercent > 0 || blow.preempt != Preempt::NONE || blow.preemptivePercent > 0
		|| blow.role == BlowRole::COUNTERFIRE || blow.role == BlowRole::OVERWATCH;
	const auto * victim = attack.defender;
	const auto struck = std::ranges::find(spent.targets, victim->unitId(), &EngagementTarget::unit);
	strikeAftermath::PrimaryHit hit{.landed = struck != spent.targets.end(), .temporaryBefore = temporaryBefore};
	if(hit.landed)
	{
		hit.damage = hit.unmaskedDamage = struck->damage;
		hit.unmasked = true;
		hit.gone = !victim->alive();
	}
	// The Cart's lasting results of a landed shot: Ignition, Venom Poison and the Capacitor's shred.
	if(hit.landed)
	{
		auto cartAttack = attack;
		cartAttack.equipmentChosenAttack = true;
		cartAttack.equipmentPoisonAvailable = !spent.cartPoison;
		const auto cart = newHorizonsCartEffects::primaryHit(battle, cartAttack, hit.damage, temporaryBefore);
		spent.cartPoison = spent.cartPoison || cart.poison > 0;
		auto * target = cart.target ? party.get(cart.target) : nullptr;
		if(target && target->state().alive() && !target->state().isGhost())
		{
			newHorizonsCartEffects::applyIgnition(target->state(), cart);
			newHorizonsCartEffects::applyPoison(target->state(), cart, battle.battleGetOwner(attack.attacker));
			newHorizonsCartEffects::applyCapacitor(target->state(), cart);
		}
	}
	// Serpent's Embrace binds the target of a landed primary hit.
	if(hit.landed && hit.damage > 0 && newHorizonsSerpentsEmbrace::qualifiesAttack(battle, attack.attacker, victim,
		attack.shooting, attack.physicalDamage, attack.secondaryAttack))
		if(auto * bound = party.get(victim->unitId()))
			if(const auto restraint = newHorizonsSerpentsEmbrace::bindingAfterHit(battle, attack.attacker, victim,
				newHorizonsSerpentsEmbrace::marker(attack.attacker->unitId(), attack.attacker->creatureId())))
				bound->add(*restraint);
	for(const auto & plan : strikeAftermath::primaryPlans(battle, attack, hit))
	{
		auto * recipient = party.get(plan.target);
		if(!recipient || (plan.add.empty() && plan.remove.empty()))
			continue;
		engagementApplyPlan(*recipient, strikeAftermath::reachingPlan(recipient->state(), plan));
	}
}

/// No Quarter on each enemy it leaves badly hurt that Defiant does not spare: its effects, its
/// Morale activations, and the remaining retaliations of one that answers in this engagement.
void engagementNoQuarter(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow,
	const BattleAttackInfo & blowInfo, EngagementSpent & spent)
{
	// makeAttack's noQuarterAttack: only an ordinary retaliation counts as one.
	BattleAttackInfo info(blowInfo.attacker, blowInfo.defender, blowInfo.chargeDistance, blowInfo.shooting);
	info.retaliation = blow.role != BlowRole::PRIMARY && blow.preempt != Preempt::BRACE && blow.preemptivePercent <= 0
		&& blow.role != BlowRole::COUNTERFIRE && blow.role != BlowRole::OVERWATCH;
	info.bracePreemptive = blowInfo.bracePreemptive;
	info.preemptiveDamagePercent = blowInfo.preemptiveDamagePercent;
	info.cleaveDamagePercent = blowInfo.cleaveDamagePercent;
	std::vector<strikeAftermath::Hit> landed;
	for(const auto & target : spent.targets)
		landed.push_back({target.unit, target.damage});
	const auto targets = strikeAftermath::noQuarterTargets(battle, info, landed, [&party](uint32_t unit) -> const Unit *
	{
		auto * walked = party.get(unit);
		return walked ? &walked->state() : nullptr;
	});
	for(const auto id : targets)
	{
		auto * target = party.get(id);
		auto application = info;
		application.defender = &target->state();
		if(engagementDefiant(battle, target->state(), battle.battleCanUseDefiant(application,
			newHorizonsArmorer::DefiantDenialCause::NO_QUARTER), spent))
			continue;
		static const CSelector earlier([](const Bonus * bonus) { return newHorizonsOffense::isNoQuarterBonus(bonus); });
		target->remove(earlier);
		for(const auto & effect : strikeAftermath::noQuarterEffects())
			target->add(effect);
		target->state().noQuarterMoraleActivationsRemaining
			= id == party.engagement.attacker ? 2 : 1;
		if(id == party.engagement.attacker || id == party.engagement.defender)
			spent.answersLost[id == party.engagement.attacker ? 0 : 1] = true;
	}
}
}

/// The packet's own consequence (applyVendettaCasualties): Dessa's army marks the units that
/// killed its creatures.
void engagementVendetta(const CBattleInfoCallback & battle, EngagementParty & party, const CUnitState & actor,
	const EngagementSpent & spent)
{
	const auto sideOf = [&battle](const Unit & unit) { return battle.playerToSide(battle.battleGetActionController(&unit)); };
	std::vector<newHorizonsStrongholdCombat::ArmyCasualtyReceipt> casualties;
	for(const auto & target : spent.targets)
	{
		auto * victim = party.get(target.unit);
		if(!victim || target.kills <= 0 || target.damage <= 0 || !victim->state().unitType()
			|| victim->state().unitType()->warMachine != ArtifactID::NONE)
			continue;
		casualties.push_back({sideOf(actor), sideOf(victim->state()), actor.unitId(), target.unit,
			static_cast<int32_t>(std::min<int64_t>(target.kills, std::numeric_limits<int32_t>::max()))});
	}
	for(const auto & [id, mark] : newHorizonsStrongholdCombat::vendettaMarks(battle, casualties))
		if(auto * marked = party.get(id))
		{
			const auto stacking = mark.stacking;
			marked->remove(Selector::type()(BonusType::NONE).And(CSelector([stacking](const Bonus * bonus)
			{
				return bonus->stacking == stacking;
			})));
			marked->add(mark);
		}
}

/// What the blow gives back to its actor (battleSylvanStrikeAftermath::finish, then
/// battleCreatureKillRewards::finishStrike): Lucky Recovery's healing after a lucky melee blow
/// under the older Sylvan Luck rules, and a Ghost's Soul Harvest growth.
void engagementActorRewards(const CBattleInfoCallback & battle, const Blow & blow, const BattleAttackInfo & info,
	CUnitState & actor, const EngagementSpent & spent)
{
	const auto side = battle.playerToSide(battle.battleGetOwner(&actor));
	if(info.luckyStrike && !blow.ranged && actor.alive() && (side == BattleSide::ATTACKER || side == BattleSide::DEFENDER))
	{
		const auto fortune = battle.getBattle()->getSylvanLuckState(side);
		if(fortune.active() && fortune.luckyRecovery && !fortune.tactics.enabled)
		{
			const bool allTargets = LIBRARY->engineSettings()->getBoolean(EGameSettings::COMBAT_LUCKY_STRIKE_AFFECTS_ALL_TARGETS);
			int64_t landed = 0;
			for(const auto & target : spent.targets)
				if(allTargets || target.unit == blow.victim)
					landed += std::min(target.damage, target.healthBefore);
			if(auto healing = newHorizonsCombatSkills::luckyRecoveryAmount(landed, false, true); healing > 0)
				actor.heal(healing, EHealLevel::HEAL, EHealPower::PERMANENT);
		}
	}
	std::set<uint32_t> credited;
	int64_t killed = 0;
	for(const auto & target : spent.targets)
		if(target.harvest && target.kills > 0 && credited.insert(target.unit).second)
			killed += target.kills;
	newHorizonsSoulHarvest::grant(battle, actor, killed);
}

void engagementRedemption(const CBattleInfoCallback & battle, EngagementParty & party,
	const std::vector<std::pair<uint32_t, int64_t>> & kills)
{
	struct Loss
	{
		uint32_t unit;
		PlayerColor owner;
		int64_t maximumHP;
	};
	std::vector<Loss> losses;
	for(const auto & [id, killed] : kills)
		if(auto * struck = killed > 0 ? party.get(id) : nullptr)
			losses.push_back({id, battle.battleGetOwner(&struck->state()), killed * struck->state().getMaxHealth()});
	if(losses.empty())
		return;
	for(const auto * live : battle.battleGetAllUnits(false))
	{
		const auto & unit = party.current(*live);
		if(!unit.alive() || unit.isClone() || unit.getPhantomInitialIntegrity() > 0 || !unit.mayHaveBonusType(BonusType::NONE))
			continue;
		const auto prayer = consecratedArms::activePrayer(unit, consecratedArms::Prayer::VICARIOUS_REDEMPTION);
		if(!prayer)
			continue;
		const auto conversion = consecratedArms::prayerValues(unit, consecratedArms::Prayer::VICARIOUS_REDEMPTION)
			.redemptionConversionBP;
		const bool communion = prayer->policy.has(consecratedArms::Perk::COMMUNION_OF_SAINTS);
		const auto owner = battle.battleGetOwner(&unit);
		for(const auto & loss : losses)
		{
			const bool self = loss.unit == unit.unitId();
			if(loss.owner == owner && (self || communion))
				party.get(unit.unitId())->state().gainRedemptionShield(loss.maximumHP, conversion, !self);
		}
	}
}

namespace
{
/// The Tent's tonic heals the attacker after its own melee blow struck (resolveTentTonic), and is spent.
void engagementTentTonic(const Blow & blow, WalkedUnit & actorUnit, const EngagementSpent & spent)
{
	auto & actor = actorUnit.state();
	if(blow.role != BlowRole::PRIMARY || blow.ranged || blow.cleavePercent > 0 || blow.preempt != Preempt::NONE
		|| blow.preemptivePercent > 0 || !actor.tentRiders.tonicArmed)
		return;
	const auto struck = std::ranges::find(spent.targets, blow.victim, &EngagementTarget::unit);
	const auto removed = struck == spent.targets.end() ? 0 : std::max<int64_t>(0, struck->damage);
	if(removed <= 0)
		return;
	auto amount = newHorizonsEquipment::tentTonicRestoration(actor.tentRiders, removed);
	actor.tentRiders.clear();
	if(amount > 0 && actor.alive())
		actor.heal(amount, livingPermanentHealingLevel(actor), EHealPower::PERMANENT);
}

/// Arcane Reprisal's magical strikes back at the units that struck an inspired one (publishReprisals).
void engagementReprisals(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow,
	const EngagementSpent & spent, Outcome & outcome)
{
	const bool attackersBlow = blow.actor == party.engagement.attacker;
	for(const auto & receipt : spent.reprisals)
	{
		auto * target = party.get(receipt.target);
		if(!target)
			continue;
		auto & state = target->state();
		auto amount = arcaneInspiration::reprisalDamage(battle, state, receipt.rawDamage);
		if(amount <= 0)
			continue;
		const auto countBefore = state.getCount();
		const auto healthBefore = state.getAvailableHealth();
		state.damage(amount, false, DamageProvenance::SPELL);
		if(!state.alive() && walkRises(state))
			outcome.rose = true;
		walkRecord(party.engagement, outcome, receipt.target, !attackersBlow, healthBefore - state.getAvailableHealth(),
			countBefore - state.getCount());
	}
}
}

/// Bulwark sends part of what a Defending victim's hit took back at its striker, once the blow's
/// packet is over and before the spells after the attack.
void engagementReflect(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow,
	const BattleAttackInfo & info, CUnitState & actor, CUnitState & victim, const std::vector<EngagementTarget> & targets,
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
	const bool spines = strikeAftermath::toxicSpinesReady(battle, victim, blow.ranged);
	actor.damage(reflected, false, DamageProvenance::PHYSICAL_CREATURE);
	if(!actor.alive() && walkRises(actor))
		outcome.rose = true;
	if(spines && reflected > 0)
		strikeAftermath::applyToxicSpines(battle, actor, victim, reflected);
	walkRecord(engagement, outcome, actor.unitId(), !attackersBlow, healthBefore - actor.getAvailableHealth(),
		countBefore - actor.getCount());
}

void engagementAftermath(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow,
	const BattleAttackInfo & info, WalkedUnit & actorUnit, WalkedUnit & victimUnit, int64_t temporaryBefore,
	EngagementSpent & spent, Outcome & outcome)
{
	engagementActorRewards(battle, blow, info, actorUnit.state(), spent);
	// Divine Retribution records each judged hit on its attacker.
	for(const auto & target : spent.targets)
		if(auto * victim = target.judged ? party.get(target.unit) : nullptr)
			for(auto & [removed, judgment] : newHorizonsDivineRetribution::judgments(battle, &actorUnit.state(), &victim->state(),
				target.damage))
			{
				newHorizonsOrdinaryStrike::EffectPlan plan;
				plan.target = actorUnit.state().unitId();
				plan.remove = std::move(removed);
				plan.add.push_back(std::move(judgment));
				engagementApplyPlan(actorUnit, plan);
			}
	engagementVendetta(battle, party, actorUnit.state(), spent);
	std::vector<std::pair<uint32_t, int64_t>> kills;
	for(const auto & target : spent.targets)
		kills.emplace_back(target.unit, target.kills);
	engagementRedemption(battle, party, kills);
	engagementPrimaryPlans(battle, party, blow, info, temporaryBefore, spent);
	engagementTentTonic(blow, actorUnit, spent);
	engagementReprisals(battle, party, blow, spent, outcome);
	std::vector<strikeAftermath::Hit> landed;
	for(const auto & target : spent.targets)
		landed.push_back({target.unit, target.damage});
	for(const auto & plan : strikeAftermath::hardenedMarks(battle, landed, [&party](uint32_t unit) -> const Unit *
		{
			auto * walked = party.get(unit);
			return walked ? &walked->state() : nullptr;
		}))
		engagementApplyPlan(*party.get(plan.target), plan);
	// A unit Last Stand saved takes the Defend stance (applyDefendStance), which the blows after
	// this one meet: its Defense, and the reactions of a Defending unit.
	for(const auto & target : spent.targets)
		if(auto * saved = target.stand ? party.get(target.unit) : nullptr)
			if(const auto stance = strikeAftermath::defendStance(battle, saved->state()))
			{
				spent.stood.push_back(target.unit);
				for(const auto & effect : stance->bonuses)
					saved->add(effect, true);
				if(stance->holdFastBonus)
					saved->add(*stance->holdFastBonus);
				saved->state().defensiveStanceMeleeBonus = stance->meleeDefenseBonus;
				saved->state().defensiveStanceRangedBonus = stance->rangedDefenseBonus;
				saved->state().movedDefendStance = false;
			}
	engagementAttackerFields(battle, party, blow, info, actorUnit, victimUnit, spent);
	engagementNoQuarter(battle, party, blow, info, spent);
	// Petrifying Blood marks each unit it guards that a melee blow struck; its stare follows the action.
	if(!blow.ranged)
		for(const auto & target : spent.targets)
			if(auto * recipient = party.get(target.unit))
			{
				const BattleAttackInfo incoming(&actorUnit.state(), &recipient->state(), 0, false);
				if(newHorizonsPetrifyingBlood::qualifies(battle, &actorUnit.state(), recipient->state(), target.damage, false,
					incoming.physicalDamage))
					recipient->state().petrifyingBloodRound = battle.battleGetRound();
			}
}

void engagementFocusPaid(const Blow & blow, WalkedUnit & actorUnit)
{
	auto & actor = actorUnit.state();
	if(blow.ranged && actor.alive() && !actor.isGhost() && newHorizonsFocusMagic::active(actor))
	{
		auto paid = newHorizonsFocusMagic::consume(actor);
		newHorizonsOrdinaryStrike::EffectPlan plan;
		plan.target = actor.unitId();
		plan.remove = std::move(paid.remove);
		plan.add = std::move(paid.add);
		engagementApplyPlan(actorUnit, plan);
	}
}
}

VCMI_LIB_NAMESPACE_END
