/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CHealth.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
namespace battle
{
HealInfo CHealth::heal(int64_t & amount, EHealLevel level, EHealPower power,
	const bool trackCasualtyProvenance, const bool healSurvivingWounds)
{
	if(!healSurvivingWounds && level != EHealLevel::RESURRECT)
		throw std::invalid_argument("Casualty-only recovery requires Resurrection accounting");
	const int32_t unitHealth = maximumPerCreature();
	const int32_t oldCount = getCount();

	int64_t maxHeal = std::numeric_limits<int64_t>::max();

	switch(level)
	{
	case EHealLevel::HEAL:
		maxHeal = capacityHealthTracking
			? static_cast<int64_t>(getCount()) * unitHealth - creatureHealthAvailable()
			: (getCount() > 0 ? std::max(0, unitHealth - firstHPleft) : 0);
		if(shadowGiftMaximumHealthLost > 0)
			maxHeal = std::min(maxHeal, total() - creatureHealthAvailable());
		break;
	case EHealLevel::RESURRECT:
		maxHeal = total() - creatureHealthAvailable();
		maxHeal -= static_cast<int64_t>(unusableRemains) * unitHealth;
		break;
	default:
		assert(level == EHealLevel::OVERHEAL);
		// Preserve legacy Overheal behaviour for ordinary units. Once Shadow Gift
		// has reduced this stack's battle cap, healing cannot grow it past that cap.
		if(shadowGiftMaximumHealthLost > 0)
			maxHeal = total() - creatureHealthAvailable();
		break;
	}

	if(!healSurvivingWounds)
		maxHeal -= std::max<int64_t>(0, static_cast<int64_t>(getCount()) * unitHealth - creatureHealthAvailable());
	vstd::amax(maxHeal, 0);
	vstd::abetween(amount, int64_t(0), maxHeal);

	if(amount == 0)
		return {};
	if(trackCasualtyProvenance && level != EHealLevel::HEAL)
		ensureCasualtyProvenanceLedger();
	if(!healSurvivingWounds)
		preserveCapacityHealth();
	if(capacityHealthTracking)
	{
		healCapacityHealth(amount, level, healSurvivingWounds);
	}
	else
		setFromTotal(creatureHealthAvailable() + amount);
	const int32_t restored = std::max(0, getCount() - oldCount);

	if(power == EHealPower::ONE_BATTLE)
	{
		addResurrected(restored);
		if(trackCasualtyProvenance && level != EHealLevel::HEAL && restored > 0)
			removeNewestUsableCasualties(restored, true, level == EHealLevel::OVERHEAL);
	}
	else
	{
		if(trackCasualtyProvenance && level != EHealLevel::HEAL && restored > 0)
			removeNewestUsableCasualties(restored, false, level == EHealLevel::OVERHEAL);
		assert(power == EHealPower::PERMANENT);
	}
	if(trackCasualtyProvenance)
		validateCasualtyProvenanceLedger();

	return HealInfo(amount, getCount() - oldCount);
}

}
