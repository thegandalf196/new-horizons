/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementReactions.h"
#include "EngagementShares.h"
#include "EngagementWalkParts.h"

#include "../CBattleInfoCallback.h"
#include "../IBattleState.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsConfluxCombatSpecialties.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsOffense.h"
#include "../NewHorizonsSoulHarvest.h"
#include "../BodyHealthLoss.h"
#include "../ConsecratedArmsCombat.h"
#include "../NewHorizonsArmorer.h"
#include "../StrikeAftermath.h"
#include "../SupportMachineMarkers.h"
#include "../UnitShieldState.h"
#include "../resistance/DamageClassification.h"
#include "../../GameLibrary.h"
#include "../../IGameSettings.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::walking
{
namespace
{
/// Whether a lucky blow's further victims are struck lucky as well (applyBattleEffects).
bool walkLuckReachesAll(const CBattleInfoCallback & battle)
{
	const auto rules = battle.getBattle()->getLuckRollRules();
	return rules.diceSize != 0 ? rules.affectsAllTargets
		: LIBRARY->engineSettings()->getBoolean(EGameSettings::COMBAT_LUCKY_STRIKE_AFFECTS_ALL_TARGETS);
}
}

EngagementWatch walkWatchBefore(const Engagement & engagement, const Blow & blow, const CUnitState & actor,
	const EngagementSpent & spent, Outcome & outcome)
{
	EngagementWatch watch{blow.actor == engagement.attacker && blow.role == BlowRole::PRIMARY && !spent.firstMet,
		actor.tentRiders.tonicArmed, actor.getAvailableHealth(), outcome.blows.size()};
	// A forecast walks the first blow at its kill thresholds; what else it walks grows with the rolls.
	if(engagement.coupled && outcome.unshown.empty())
	{
		if(watch.first && !outcome.blows.empty())
			outcome.unshown = BEFORE_FIRST_BLOW;
		else if(spent.sentBack)
			outcome.unshown = SENT_BACK_LATER;
	}
	return watch;
}

void walkWatchHit(const CBattleInfoCallback & battle, const EngagementWatch & watch, const Blow & blow,
	const CUnitState & actor, const CUnitState & victim, const EngagementSpent & spent, Outcome & outcome)
{
	if(!watch.first || !outcome.unshown.empty())
		return;
	bool heals = watch.tonic && !blow.ranged;
	const auto side = battle.playerToSide(battle.battleGetOwner(&actor));
	if(!blow.ranged && (side == BattleSide::ATTACKER || side == BattleSide::DEFENDER))
	{
		const auto fortune = battle.getBattle()->getSylvanLuckState(side);
		heals = heals || (fortune.active() && fortune.luckyRecovery && !fortune.tactics.enabled);
	}
	bool burns = !spent.reprisals.empty() || reactions::bulwarkReflection(battle, actor, victim, blow.ranged) > 0;
	for(const auto & target : spent.targets)
		if(target.unit != victim.unitId())
			if(const auto * other = battle.battleGetUnitByID(target.unit))
				burns = burns || reactions::bulwarkReflection(battle, actor, *other, blow.ranged) > 0;
	for(const auto & reaction : spent.reactions)
	{
		const auto kind = reaction.held.kind;
		heals = heals || ((kind == events::Kind::LIFE_DRAIN || kind == events::Kind::VAMPIRISM) && reaction.self == actor.unitId());
		burns = burns || (kind == events::Kind::FIRE_SHIELD && reaction.other == actor.unitId());
	}
	if(heals && burns)
		outcome.unshown = HEALS_AND_BURNS;
}

void walkWatchAfter(const EngagementWatch & watch, const CUnitState & actor, EngagementSpent & spent, Outcome & outcome)
{
	if(watch.first || actor.getAvailableHealth() >= watch.strikerHealth)
		return;
	spent.sentBack = true;
	// What came back reads counts a blow other than the first left, or was capped by the health
	// the blows before it left: it no longer grows with the rolls.
	if(outcome.unshown.empty() && (watch.before > 1 || std::ranges::any_of(spent.targets, [](const EngagementTarget & target)
		{
			return target.damage >= target.healthBefore || target.beforeDefense > target.healthBefore;
		})))
		outcome.unshown = SENT_BACK_LATER;
}

/// A stack the server leaves to rise again is not destroyed for Cleave.
bool walkRises(const CUnitState & unit)
{
	return unit.valOfBonuses(BonusType::REBIRTH) > 0 && unit.canCast() && unit.getPhantomInitialIntegrity() == 0;
}

/// Whether blow `index` meets a unit the walk has dead that the server raised again: its victim,
/// a further victim it strikes for certain, or the actor of a blow that is no answer.
bool engagementRisen(const Engagement & engagement, int index, const Blow & blow, const WalkedUnit * actorUnit,
	const WalkedUnit * victimUnit, const EngagementParty & party)
{
	const auto risen = [&party](uint32_t id)
	{
		const auto * unit = party.walked(id);
		return unit && !unit->alive() && walkRises(*unit);
	};
	const bool answer = blow.role == BlowRole::RETALIATION || blow.role == BlowRole::FIRST_STRIKE
		|| blow.role == BlowRole::RANGED_RETALIATION;
	if((victimUnit && risen(blow.victim)) || (!answer && actorUnit && risen(blow.actor)))
		return true;
	return std::ranges::any_of(engagement.shares, [&](const Share & share)
	{
		return share.ofBlow == index && share.kind == ShareKind::AREA && risen(share.victim);
	});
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
	const CUnitState & victim, int64_t struck, std::array<bool, 2> & spent, const DamageContext & context)
{
	const auto side = battle.playerToSide(battle.battleGetOwner(&victim));
	const auto index = engagementSideIndex(side);
	if(!index || spent[*index] || battle.getBattle()->armorerLastStandUsed(side)
		|| !newHorizonsArmorer::canTriggerLastStand(battle.battleGetOwnerHero(&victim), &victim)
		|| !newHorizonsArmorer::isEligiblePhysicalAttack(info.attacker, info.physicalDamage))
		return std::nullopt;
	const auto preview = previewShieldDamage(victim, struck, DamageProvenance::PHYSICAL_CREATURE, &context);
	if(!preview || preview->healthLoss < victim.getAvailableHealth())
		return std::nullopt;
	const auto result = newHorizonsArmorer::resolveLastStandDamage(struck, struck - preview->postShield, 1,
		victim.getAvailableHealth(), true, false);
	if(!result.triggered)
		return std::nullopt;
	spent[*index] = true;
	return result.damageToApply;
}

EngagementHit engagementHit(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow,
	const BattleAttackInfo & info, WalkedUnit & victimUnit, Roll roll, bool attackersBlow, EngagementSpent & spent)
{
	auto & victim = victimUnit.state();
	EngagementHit hit{BlowOutcome{blow, battle.calculateDmgRange(info)}};
	auto & result = hit.made;
	result.lucky = info.luckyStrike;
	result.unlucky = info.unluckyStrike;
	result.doubled = info.deathBlow || info.doubleDamage;
	hit.consumed = engagementConsumed(battle, info, victim);
	strikeAftermath::victimBeforeHit(battle, info, victim);
	const auto countBefore = victim.getCount();
	const auto healthBefore = victim.getAvailableHealth();
	const bool harvest = newHorizonsSoulHarvest::qualifies(battle, *info.attacker, victim, info.physicalDamage);
	const bool judged = (strikeProvenance(info.attacker, info.physicalDamage) == DamageProvenance::PHYSICAL_CREATURE
		|| (!blow.secondary && newHorizonsCombatSkills::isOrdinaryCreatureAttacker(info.attacker)))
		&& info.attacker->unitSide() != victim.unitSide();
	auto struck = engagementPick(result.range.damage, roll, attackersBlow);
	// The hit's damage context, as applyBattleEffects gives it: Last Stand reads the shields
	// it would meet, and the hit then meets them.
	auto context = consecratedArms::strikeDamageContext(spent.vow, victim, strikeDamageClass(info));
	context.machineMarkers = static_cast<int8_t>(std::max(1,
		supportMachineMarkers::attackMarkers(battle, info.attacker, victim, info.shooting)));
	// The attacker's first blow, whichever unit it strikes: what a forecast sets it to strike.
	if(attackersBlow && blow.role == BlowRole::PRIMARY && !spent.firstMet)
	{
		spent.firstMet = true;
		if(spent.firstStruck)
			struck = std::clamp(*spent.firstStruck, result.range.damage.min, result.range.damage.max);
	}
	const auto stand = engagementLastStand(battle, info, victim, struck, spent.lastStand, context);
	if(stand)
		struck = *stand;
	// What the hit takes: shields and the unit's health cap it, and a clone takes none of it.
	int64_t postShield = 0;
	victim.damageWithContext(struck, false, strikeProvenance(info.attacker, info.physicalDamage), context, &postShield);
	if(const auto reprisal = arcaneInspiration::captureReprisal(battle, info, postShield))
		spent.reprisals.push_back(*reprisal);
	// What the victim lost: a clone vanishes whole, whatever the blow's amount.
	result.damage = healthBefore - victim.getAvailableHealth();
	result.kills = countBefore - victim.getCount();
	if(hit.consumed.bastion)
		victim.armorerBastionRound = battle.battleGetRound();
	const auto side = battle.playerToSide(battle.battleGetOwner(&victim));
	strikeAftermath::victimAfterHit(battle, {.attacker = info.attacker, .victim = &victim,
		.victimHero = side == BattleSide::ATTACKER || side == BattleSide::DEFENDER ? battle.battleGetFightingHero(side) : nullptr,
		.physical = info.physicalDamage, .shot = blow.ranged,
		.spellLike = blow.ranged && info.attacker->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK), .damage = struck,
		.postShield = postShield, .healthBefore = healthBefore}, victim);
	hit.stand = stand.has_value();
	if(hit.stand)
	{
		victim.armorerLastStandDefending = true;
		victim.defending = true;
		victim.movedDefendStance = false;
	}
	// applyBattleEffects' payload entry: the hit scaled back up by what the defences took off it.
	const auto & range = result.range;
	spent.targets.push_back({victim.unitId(), struck,
		range.damage.max > 0 ? struck * range.damageBeforeDefense.max / range.damage.max : 0, healthBefore, result.kills,
		harvest && !walkRises(victim), judged, hit.stand});
	if(engagement.coupled)
		engagementCollect(battle, victim, CombatEventType::AFTER_ATTACKED, info.attacker->unitId(), spent.reactions);
	if(!victim.alive())
	{
		if(walkRises(victim))
			spent.rose = true;
		else if(battle.battleMatchOwner(info.attacker, &victim))
			spent.destroyed.push_back(victim.unitId());
	}
	return hit;
}

void engagementCleave(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow, Roll roll, bool chances,
	EngagementSpent & spent, Outcome & outcome)
{
	auto * attackerUnit = party.get(blow.actor);
	auto destroyed = std::move(spent.destroyed);
	if(!attackerUnit || destroyed.empty() || !battle.battleCanTriggerCleave(&attackerUnit->state()))
		return;
	auto & attacker = attackerUnit->state();
	const auto order = [&battle](uint32_t id)
	{
		int lowest = GameConstants::BFIELD_SIZE;
		if(const auto * unit = battle.battleGetUnitByID(id))
			for(const auto hex : unit->getHexes())
				lowest = std::min<int>(lowest, hex.toInt());
		return std::pair{lowest, id};
	};
	std::ranges::sort(destroyed, [&order](uint32_t left, uint32_t right) { return order(left) < order(right); });
	for(const auto id : destroyed)
	{
		const auto * live = battle.battleGetUnitByID(id);
		const auto * selected = live ? battle.battleSelectCleaveTarget(&attacker, live,
			[&party](const Unit * unit) { return &party.current(*unit); }) : nullptr;
		auto * victimUnit = selected ? party.get(selected->unitId()) : nullptr;
		if(!victimUnit)
			continue;
		attacker.cleaveUsedThisActivation = true;
		// A whole makeAttack of its own: its victim's pre-emptive strikes, then the blow with what
		// follows it. The answer still to come follows the blow that provoked it, not this one.
		const Blow cleave{.actor = blow.actor, .victim = selected->unitId(), .actorPos = blow.actorPos,
			.cleavePercent = newHorizonsOffense::CLEAVE_DAMAGE_PERCENT};
		const auto provoked = std::pair{spent.provokerFrozen, spent.previousDamage};
		EngagementPreempts preempts;
		for(const auto & preempt : reactions::preempts(battle, attacker, victimUnit->state(), cleave))
			preempts.emplace_back(-1, preempt);
		if(engagementPreempts(battle, party, preempts, roll, chances, spent, outcome) && attacker.alive()
			&& victimUnit->state().alive())
		{
			auto made = engagementStrike(battle, party, cleave, -1, *attackerUnit, *victimUnit, roll, chances, spent, outcome);
			walkRecord(party.engagement, outcome, cleave.victim, true, made.damage, made.kills);
			if(cleave.victim == party.engagement.defender)
				outcome.blows.push_back(std::move(made));
		}
		std::tie(spent.provokerFrozen, spent.previousDamage) = provoked;
		return;
	}
}

void walkRecord(const Engagement & engagement, Outcome & outcome, uint32_t victim, bool attackers, int64_t damage,
	int64_t kills)
{
	if(victim == (attackers ? engagement.defender : engagement.attacker))
	{
		(attackers ? outcome.dealt : outcome.taken) += damage;
		(attackers ? outcome.killed : outcome.lost) += kills;
		return;
	}
	const auto found = std::ranges::find_if(outcome.shared, [victim, attackers](const SharedHit & hit)
	{
		return hit.victim == victim && hit.attackers == attackers;
	});
	if(found == outcome.shared.end())
		outcome.shared.push_back({victim, attackers, damage, kills});
	else
	{
		found->damage += damage;
		found->kills += kills;
	}
}

EngagementParty::EngagementParty(const CBattleInfoCallback & battle, const Engagement & engagement, WalkedUnit & attacker,
	WalkedUnit & defender)
	: battle(battle), engagement(engagement), attacker(attacker), defender(defender)
{
}

WalkedUnit * EngagementParty::get(uint32_t id)
{
	if(id == engagement.attacker)
		return &attacker;
	if(id == engagement.defender)
		return &defender;
	if(const auto found = others.find(id); found != others.end())
		return found->second.get();
	const auto * live = battle.battleGetUnitByID(id);
	if(!live)
		return nullptr;
	return others.emplace(id, std::make_unique<WalkedUnit>(*live, engagementFacts(battle, *live).endable)).first->second.get();
}

const Unit & EngagementParty::current(const Unit & live)
{
	if(live.unitId() == engagement.attacker)
		return attacker.state();
	if(live.unitId() == engagement.defender)
		return defender.state();
	const auto found = others.find(live.unitId());
	return found != others.end() ? found->second->state() : live;
}

const CUnitState * EngagementParty::walked(uint32_t id) const
{
	if(id == engagement.attacker)
		return &std::as_const(attacker).state();
	if(id == engagement.defender)
		return &std::as_const(defender).state();
	const auto found = others.find(id);
	return found != others.end() ? &std::as_const(*found->second).state() : nullptr;
}

void engagementShares(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow, int index, Roll roll,
	EngagementSpent & spent, Outcome & outcome)
{
	static const CSelector untilTakingIndirectDamage(Bonus::UntilTakingIndirectDamage);
	static const CSelector untilBeingAttacked(Bonus::UntilBeingAttacked);
	static const CSelector frozenMarker(newHorizonsFrozen::isMarker);
	const auto & engagement = party.engagement;
	const bool attackersBlow = blow.actor == engagement.attacker;
	auto & actor = party.get(blow.actor)->state();
	// The further hits share the blow's chances; a secondary victim is struck lucky only if the
	// rules say so. Relentless Assault adds to the area's victims, not to Storm Herald's jumps.
	const auto strike = [&](const Blow & made, WalkedUnit & walked, bool secondary)
	{
		auto info = blowInfo(made, actor, walked.state());
		info.luckyStrike = spent.struck.lucky && (!secondary || walkLuckReachesAll(battle));
		info.unluckyStrike = spent.struck.unlucky;
		info.deathBlow = spent.struck.deathBlow;
		info.doubleDamage = spent.struck.doubleDamage;
		info.relentlessAssaultDamagePercent = secondary ? spent.struck.relentlessPercent : 0;
		if(!secondary)
			info.sampledBaseDamage = spent.struck.sampledBase;
		const auto hit = engagementHit(battle, engagement, made, info, walked, roll, attackersBlow, spent);
		if(hit.made.damage > 0)
			walked.end(untilBeingAttacked);
		if(hit.consumed.shatter)
			walked.end(frozenMarker);
		if(secondary)
			walked.end(untilTakingIndirectDamage);
		walkRecord(engagement, outcome, made.victim, attackersBlow, hit.made.damage, hit.made.kills);
	};
	for(const auto & share : engagement.shares)
	{
		if(share.ofBlow != index)
			continue;
		if(share.kind == ShareKind::JUMP)
		{
			const auto * source = battle.battleGetUnitByID(blow.actor);
			const auto * primary = battle.battleGetUnitByID(blow.victim);
			if(!source || !primary)
				continue;
			for(const auto * target : newHorizonsConfluxCombat::stormHeraldTargets(battle, *source, *primary, share.jumps,
				[&party](const Unit & unit) { return party.current(unit).alive(); }))
				if(auto * walked = party.get(target->unitId()))
				{
					Blow jump = blow;
					jump.victim = target->unitId();
					jump.victimPos = BattleHex::INVALID;
					strike(jump, *walked, false);
				}
		}
		else if(share.kind == ShareKind::AREA && share.victim != blow.victim && share.victim != blow.actor)
		{
			auto * walked = party.get(share.victim);
			if(!walked || !walked->state().alive())
				continue;
			Blow secondary = blow;
			secondary.victim = share.victim;
			secondary.victimPos = BattleHex::INVALID;
			secondary.secondary = true;
			strike(secondary, *walked, true);
		}
	}
}

void engagementRain(const CBattleInfoCallback & battle, EngagementParty & party, const Share & share, Outcome & outcome)
{
	const auto & engagement = party.engagement;
	int64_t dealt = 0;
	for(const auto & made : outcome.blows)
		if(made.blow.actor == engagement.attacker && made.blow.victim == engagement.defender && made.blow.ranged)
			dealt += made.damage;
	const auto * target = battle.battleGetUnitByID(engagement.defender);
	if(dealt <= 0 || !target)
		return;
	auto & shooter = party.attacker.state();
	const auto * chosen = shares::rainVictim(battle, shooter, *target,
		[&party](const Unit & unit) -> const Unit & { return party.current(unit); });
	auto * walked = chosen ? party.get(chosen->unitId()) : nullptr;
	if(!walked)
		return;
	auto & victim = walked->state();
	auto [amount, magical] = shares::rainDamage(shooter, victim, share, dealt);
	if(amount <= 0)
		return;
	const auto countBefore = victim.getCount();
	const auto healthBefore = victim.getAvailableHealth();
	victim.damage(amount, false, magical ? DamageProvenance::SPELL : DamageProvenance::PHYSICAL_CREATURE);
	if(!victim.alive() && walkRises(victim))
		outcome.rose = true;
	walkRecord(engagement, outcome, victim.unitId(), true, healthBefore - victim.getAvailableHealth(),
		countBefore - victim.getCount());
}
}

VCMI_LIB_NAMESPACE_END
