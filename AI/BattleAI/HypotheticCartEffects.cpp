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
		newHorizonsCartEffects::applyIgnition(*target, hit);
		// Expected-value ignition burn (target may stay or move off the burning hex); PERIODIC never removes machine markers.
		auto expected = newHorizonsCartEffects::hellforgeDamage(battle, *target, hit.hellforge) / 2;
		if(expected > 0)
			target->damageWithContext(expected, false, battle::DamageProvenance::MAGICAL_CREATURE,
				{battle::DamageClass::MAGICAL, battle::DamageOrigin::PERIODIC});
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
