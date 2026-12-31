/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AttackForecast.h"

#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/engagement/Engagement.h"

namespace horizonsBattleForecast
{
int strikeCount(const CPlayerBattleCallback & battle, const battle::Unit & unit, bool shot)
{
	const auto * state = dynamic_cast<const battle::CUnitState *>(&unit);
	if(shot && state && state->rangedFollowUpDamagePercent > 0)
		return 1;
	return shot ? battle::engagement::volleyShots(battle, unit)
		: std::max(1, battle::engagement::blowCount(battle, unit, battle::engagement::blowSide(battle, unit), false));
}

AttackForecast forecast(const CPlayerBattleCallback & battle, BattleAttackInfo hit, int strikes, bool priceCounter)
{
	namespace engagement = battle::engagement;
	std::shared_ptr<battle::CUnitState> movedShooter;
	if(hit.shooting && hit.attacker && hit.attackerPos.isValid() && hit.attackerPos != hit.attacker->getPosition())
	{
		movedShooter = hit.attacker->acquireState();
		movedShooter->setPosition(hit.attackerPos);
		movedShooter->movedThisActivation = true;
		hit.attacker = movedShooter.get();
		if(!movedShooter->isBallista())
			strikes = 1;
	}
	auto described = hit.shooting ? engagement::rangedEngagement(battle, *hit.attacker, *hit.defender, hit.defenderPos)
		: engagement::meleeEngagement(battle, *hit.attacker, *hit.defender,
			{hit.attackerPos, hit.chargeDistance, hit.voluntaryFlightDistance, hit.defenderPos});
	engagement::enchant(described, hit.enchantedDamagePercent);
	// Its middle walk also prices an attack whose forecast the player is not shown (too many
	// outcomes, the after-hit roll cap, a unit rising again): it is nearer the server than the
	// one-blow estimate, and counting a forecast's outcomes on every AI call costs too much.
	if(described.supported())
	{
		const auto middle = engagement::walk(battle, described, *hit.attacker, *hit.defender, engagement::Roll::MID);
		AttackForecast result{{middle.dealt, middle.dealt}, {middle.taken, middle.taken}, {}};
		for(const auto & shared : middle.shared)
			result.shared.emplace_back(shared.victim, shared.damage);
		return result;
	}
	// The earlier pricing: what the area strikes beside the target, one blow each.
	std::vector<std::pair<uint32_t, int64_t>> shared;
	for(const auto & share : engagement::estimateShares(battle, hit, hit.defenderPos.isValid() ? hit.defenderPos
		: hit.defender->getPosition()))
		shared.emplace_back(share.victim, std::midpoint(share.range.damage.min, share.range.damage.max));
	DamageEstimation counter;
	const auto first = battle.battleEstimateDamage(hit, !hit.shooting && (priceCounter || strikes > 1) ? &counter : nullptr);
	if(strikes <= 1)
		return {first.damage, counter.damage, std::move(shared)};
	const auto attacker = hit.attacker->acquireState();
	const auto defender = hit.defender->acquireState();
	const auto health = defender->getAvailableHealth();
	auto opening = std::midpoint(first.damage.min, first.damage.max);
	defender->damage(opening);
	if(auto answer = std::midpoint(counter.damage.min, counter.damage.max); answer > 0)
		attacker->damage(answer);
	hit.attacker = attacker.get();
	hit.defender = defender.get();
	hit.chargeDistance = hit.voluntaryTravelDistance = hit.voluntaryFlightDistance = 0;
	for(int index = 1; index < strikes && attacker->alive() && defender->alive(); ++index)
	{
		attacker->afterAttack(hit.shooting, false);
		hit.ordinaryAttackIndex = hit.equipmentAttackIndex = index;
		const auto next = battle.battleEstimateDamage(hit).damage;
		auto applied = std::midpoint(next.min, next.max);
		if(applied <= 0)
			break;
		defender->damage(applied);
	}
	const auto damage = health - defender->getAvailableHealth();
	return {{damage, damage}, counter.damage, std::move(shared)};
}
}
