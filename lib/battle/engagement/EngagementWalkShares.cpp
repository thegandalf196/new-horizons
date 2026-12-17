/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementShares.h"
#include "EngagementWalkParts.h"

#include "../CBattleInfoCallback.h"
#include "../IBattleState.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsConfluxCombatSpecialties.h"
#include "../NewHorizonsFrozen.h"
#include "../NewHorizonsOffense.h"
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

/// A stack the server leaves to rise again is not destroyed for Cleave.
bool walkRises(const CUnitState & unit)
{
	return unit.valOfBonuses(BonusType::REBIRTH) > 0 && unit.canCast() && unit.getPhantomInitialIntegrity() == 0;
}

/// Counts what a share did: on the two as dealt or taken, on a further unit by unit and side.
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

/// One hit of a share, struck as the server strikes any hit: its own range and end of it,
/// Last Stand, and what the hit uses up on its victim.
BlowOutcome walkShareHit(const CBattleInfoCallback & battle, const Blow & blow, const BattleAttackInfo & info,
	WalkedUnit & victimUnit, Roll roll, bool attackersBlow, EngagementSpent & spent)
{
	static const CSelector untilBeingAttacked(Bonus::UntilBeingAttacked);
	static const CSelector frozenMarker(newHorizonsFrozen::isMarker);
	auto & victim = victimUnit.state();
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
	result.damage = healthBefore - victim.getAvailableHealth();
	result.kills = countBefore - victim.getCount();
	if(consumed.bastion)
		victim.armorerBastionRound = battle.battleGetRound();
	if(stand)
		victim.armorerLastStandDefending = true;
	if(result.damage > 0)
		victimUnit.end(untilBeingAttacked);
	if(consumed.shatter)
		victimUnit.end(frozenMarker);
	return result;
}

/// Cleave, makeAttack's last step: after the attacker's melee blow destroyed enemies, a
/// half-damage blow on the healthiest enemy beside the first of them, once an activation.
void walkCleave(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow,
	std::vector<uint32_t> destroyed, Roll roll, bool chances, EngagementSpent & spent, Outcome & outcome)
{
	auto & attacker = party.attacker.state();
	if(destroyed.empty() || !battle.battleCanTriggerCleave(&attacker))
		return;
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
		const Blow cleave{.actor = blow.actor, .victim = selected->unitId()};
		auto info = blowInfo(cleave, attacker, victimUnit->state());
		info.cleaveDamagePercent = newHorizonsOffense::CLEAVE_DAMAGE_PERCENT;
		const auto favoured = chances && roll != Roll::MID ? std::optional(roll == Roll::HIGH) : std::nullopt;
		engagementChances(battle, cleave, attacker, victimUnit->state(), favoured, spent.fortune, info);
		auto made = walkShareHit(battle, cleave, info, *victimUnit, roll, true, spent);
		attacker.afterAttack(false, false, newHorizonsCombatSkills::isPhysicalAttackDamage(&attacker, false));
		walkRecord(party.engagement, outcome, cleave.victim, true, made.damage, made.kills);
		if(cleave.victim == party.engagement.defender)
			outcome.blows.push_back(std::move(made));
		return;
	}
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

void engagementShares(const CBattleInfoCallback & battle, EngagementParty & party, int index, Roll roll, bool chances,
	EngagementSpent & spent, Outcome & outcome)
{
	static const CSelector untilTakingIndirectDamage(Bonus::UntilTakingIndirectDamage);
	const auto & engagement = party.engagement;
	const auto & blow = engagement.blows[index];
	const bool attackersBlow = blow.actor == engagement.attacker;
	auto & actor = (attackersBlow ? party.attacker : party.defender).state();
	// The further hits share the blow's chances; a secondary victim is struck lucky only if the rules say so.
	const auto shared = [&](BattleAttackInfo & info, bool secondary)
	{
		info.luckyStrike = spent.struck.lucky && (!secondary || walkLuckReachesAll(battle));
		info.unluckyStrike = spent.struck.unlucky;
		info.deathBlow = spent.struck.deathBlow;
		info.doubleDamage = spent.struck.doubleDamage;
	};
	std::vector<uint32_t> destroyed;
	const auto destroys = [&battle, &actor](const CUnitState & unit)
	{
		return !unit.alive() && !walkRises(unit) && battle.battleMatchOwner(&actor, &unit);
	};
	if(spent.struck.victimDestroyed && destroys(party.get(blow.victim)->state()))
		destroyed.push_back(blow.victim);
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
					auto info = blowInfo(jump, actor, walked->state());
					shared(info, false);
					info.sampledBaseDamage = spent.struck.sampledBase;
					const auto made = walkShareHit(battle, jump, info, *walked, roll, attackersBlow, spent);
					walkRecord(engagement, outcome, jump.victim, attackersBlow, made.damage, made.kills);
				}
		}
		else if(share.kind == ShareKind::AREA)
		{
			auto * walked = party.get(share.victim);
			if(!walked || !walked->state().alive())
				continue;
			Blow secondary = blow;
			secondary.victim = share.victim;
			secondary.victimPos = BattleHex::INVALID;
			secondary.secondary = true;
			auto info = blowInfo(secondary, actor, walked->state());
			shared(info, true);
			const auto made = walkShareHit(battle, secondary, info, *walked, roll, attackersBlow, spent);
			walked->end(untilTakingIndirectDamage);
			walkRecord(engagement, outcome, share.victim, attackersBlow, made.damage, made.kills);
			if(destroys(walked->state()))
				destroyed.push_back(share.victim);
		}
		else if(share.kind == ShareKind::CLEAVE)
			walkCleave(battle, party, blow, destroyed, roll, chances, spent, outcome);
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
	walkRecord(engagement, outcome, victim.unitId(), true, healthBefore - victim.getAvailableHealth(),
		countBefore - victim.getCount());
}
}

VCMI_LIB_NAMESPACE_END
