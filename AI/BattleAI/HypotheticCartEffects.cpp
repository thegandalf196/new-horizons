/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HypotheticCartEffects.h"
#include "HypotheticBattle.h"
#include "StackWithBonuses.h"
#include "../../lib/battle/UnitShieldState.h"

std::optional<uint32_t> cartEffectsAI::applyPrimary(HypotheticBattle & battle,
	const newHorizonsCartEffects::PrimaryHit & hit)
{
	auto target = battle.getForUpdate(hit.target);
	if(!target || !target->alive() || target->isGhost())
		return std::nullopt;
	if(hit.hellforge > 0)
	{
		auto damage = newHorizonsCartEffects::hellforgeDamage(battle, *target, hit.hellforge);
		target->damageWithContext(damage, false, battle::DamageProvenance::MAGICAL_CREATURE,
			{battle::DamageClass::MAGICAL, battle::DamageOrigin::CREATURE_ABILITY});
		if(!target->alive())
			return hit.target;
	}
	const auto * source = battle.battleGetUnitByID(hit.source);
	newHorizonsCartEffects::applyPoison(*target, hit,
		source ? battle.battleGetOwner(source) : PlayerColor::CANNOT_DETERMINE);
	// The Capacitor's shred is deterministic: later projected spells see the reduced protection.
	newHorizonsCartEffects::applyCapacitor(*target, hit);
	return std::nullopt;
}
