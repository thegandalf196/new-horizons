/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EnchantedAttackChoice.h"

#include "AttackForecast.h"
#include "HeroActions.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/EnchantedAttack.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include <numeric>

namespace
{
/// The army value an attack destroys, less what it costs the attacker's side.
double enchantmentBalance(const CPlayerBattleCallback & battle, const CStack & actor, const BattleAttackInfo & hit)
{
	const auto expected = horizonsBattleForecast::forecast(battle, hit,
		horizonsBattleForecast::strikeCount(battle, actor, hit.shooting), true);
	const auto worth = [](const battle::Unit & unit, const DamageRange & damage)
	{
		return horizonsCombat::healthValue(unit, static_cast<double>(
			std::min(unit.getAvailableHealth(), std::midpoint(damage.min, damage.max))));
	};
	double result = worth(*hit.defender, expected.damage) - worth(actor, expected.counter);
	for(const auto & [victim, damage] : expected.shared)
		if(const auto * other = battle.battleGetUnitByID(victim))
			result += worth(*other, {damage, damage}) * (battle.battleMatchActionController(&actor, other) ? 1 : -1);
	return result;
}
}

BattleAction horizonsCombat::withEnchantment(const CPlayerBattleCallback & battle, const CStack & actor, BattleAction action)
{
	const bool shooting = action.actionType == EActionType::SHOOT;
	const int percent = shooting || action.actionType == EActionType::WALK_AND_ATTACK
		? enchantedAttack::damagePercent(battle, &actor) : 0;
	const auto aim = percent > 0 ? action.getTarget(&battle) : battle::Target{};
	if(aim.size() < (shooting ? 1u : 2u))
		return action;
	const auto & struck = aim[shooting ? 0 : 1];
	const auto * target = struck.unitValue ? struck.unitValue : battle.battleGetUnitByPos(struck.hexValue);
	if(!target)
		return action;
	const auto from = shooting ? actor.getPosition() : aim.front().hexValue;
	const int steps = shooting || from == actor.getPosition() ? 0
		: static_cast<int>(battle.battleGetDistances(&actor, actor.getPosition())[from.toInt()]);
	BattleAttackInfo hit(&actor, target, steps, shooting, shooting ? 100 : battle.battleGetDreadCavalryDamagePercent(&actor));
	hit.attackerPos = from;
	if(shooting)
		hit.defenderPos = struck.hexValue;
	hit.voluntaryTravelDistance = steps;
	hit.voluntaryFlightDistance = actor.hasBonusOfType(BonusType::FLYING) ? steps : 0;
	auto enchanted = hit;
	enchanted.enchantedDamagePercent = percent;
	const double gain = enchantmentBalance(battle, actor, enchanted) - enchantmentBalance(battle, actor, hit);
	action.enchantedAttack = gain > manaPrice(*enchantedAttack::payingHero(battle, &actor), enchantedAttack::manaCost(actor));
	return action;
}
