/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SummonHelpers.h"

namespace spells::effects::native::summon
{
void raiseHealth(const nativeEvents::Context & context, const Mechanics * mechanics, const battle::Unit & unit)
{
	const auto percent = healthRaise(mechanics);
	const auto each = static_cast<int32_t>(unit.getMaxHealth() * percent / 100);
	if(each <= 0)
		return;
	const auto wanted = raisedHealth(mechanics, unit.getAvailableHealth());
	// Not an effect of the spell: a dispel leaves it.
	nativeEvents::addBonus(context, unit, Bonus(BonusDuration::ONE_BATTLE, BonusType::STACK_HEALTH, BonusSource::OTHER, each, BonusSourceID()), true);
	// The first creature keeps its Health when the bonus arrives.
	const auto missing = wanted - unit.getAvailableHealth();
	if(missing <= 0)
		return;
	auto state = unit.acquireState();
	auto health = missing;
	state->heal(health, EHealLevel::HEAL, EHealPower::PERMANENT);
	nativeEvents::changeUnit(context, *state);
}
}
