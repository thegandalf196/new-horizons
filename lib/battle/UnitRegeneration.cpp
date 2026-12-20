/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Nature Regeneration on a unit: marking lost creature HP while the spell is
// active, forecasting the next activation's recovery and spending the marks.
#include "StdInc.h"
#include "CUnitState.h"
#include "HealingReceipt.h"
#include "../bonuses/BonusSelector.h"
#include "../spells/NewHorizonsMagic.h"
#include <algorithm>
#include <limits>

namespace battle
{

void CUnitState::markRegenerationDamage(const int64_t creatureHealthLost)
{
	// Only creature HP the stack actually lost counts: shields, temporary hit
	// points and damage beyond the stack's available HP contribute nothing.
	// Casualties count, so the marks outlive the creature that suffered them.
	if(creatureHealthLost <= 0 || regenerationRateMillionths <= 0 || !alive())
		return;
	static const SpellID regenerationSpell(SpellID::decode(std::string(newHorizonsMagic::NATURE_REGENERATION_SPELL)));
	const auto regenerationMarker = Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(regenerationSpell))
		.And(Selector::type()(BonusType::HP_REGENERATION));
	if(!hasBonus(regenerationMarker))
		return;

	const int64_t maximum = std::numeric_limits<int64_t>::max();
	const int64_t rate = std::min<int64_t>(regenerationRateMillionths,
		newHorizonsMagic::REGENERATION_MAX_RATE_MILLIONTHS);
	const int64_t marked = creatureHealthLost > maximum / rate
		? maximum
		: creatureHealthLost * rate;
	regenerationPendingMicroHealth = regenerationPendingMicroHealth > maximum - marked
		? maximum
		: regenerationPendingMicroHealth + marked;
}

int64_t CUnitState::regenerationProjectedHeal() const
{
	if(!alive() || regenerationPendingMicroHealth <= 0)
		return 0;
	// Cure's rules for a surviving stack: wounds first, then usable original
	// casualties up to the battle-start count. Temporary stacks heal wounds only.
	const int64_t pool = regenerationPendingMicroHealth / newHorizonsMagic::REGENERATION_MARK_SCALE;
	const int64_t restorable = healingCapacity(pool, livingPermanentHealingLevel(*this), EHealPower::PERMANENT);
	return newHorizonsMagic::regenerationHealAmount(regenerationPendingMicroHealth, restorable);
}

HealInfo CUnitState::spendRegenerationMarks()
{
	int64_t healing = regenerationProjectedHeal();
	regenerationPendingMicroHealth = 0;
	if(healing <= 0)
		return {};
	// The restoration is permanent. Creatures still present from a one-battle
	// restoration keep that status; the heal never converts them.
	return heal(healing, livingPermanentHealingLevel(*this), EHealPower::PERMANENT);
}

}
