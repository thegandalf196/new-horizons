/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BodyHealthLoss.h"
#include "BattleAttackInfo.h"
#include "CUnitState.h"
#include "IBattleInfoCallback.h"
#include "resistance/DamageClassification.h"
#include <algorithm>
#include <stdexcept>
namespace battle
{
DamageProvenance strikeProvenance(const Unit * attacker, bool physical)
{
	if(!physical)
		return DamageProvenance::SPELL;
	if(!attacker || attacker->isTurret() || attacker->hasBonusOfType(BonusType::SIEGE_WEAPON)
		|| attacker->unitSlot() == SlotID::WAR_MACHINES_SLOT)
		return DamageProvenance::OTHER;
	return DamageProvenance::PHYSICAL_CREATURE;
}

void adjustShieldedCasualtyRange(const BattleAttackInfo & attack, DamageEstimation & estimate)
{
	const auto * state = dynamic_cast<const CUnitState *>(attack.defender);
	if(!state || !state->alive() || state->isClone() || state->getPhantomInitialIntegrity() > 0)
		return;
	if(state->getHealth().getTemporaryHitPoints() <= 0 && state->getGuardianSpiritHitPoints() <= 0
		&& state->getArcaneWardHitPoints() <= 0 && state->getRedemptionShieldHitPoints() <= 0)
		return;

	const auto provenance = strikeProvenance(attack.attacker, attack.physicalDamage);
	const DamageContext context{strikeDamageClass(attack), DamageOrigin::CREATURE_STRIKE};
	const auto casualties = [&](int64_t damage) -> int64_t
	{
		// The strike has no shared-action casualty quota here. All shield queries are read-only.
		auto afterShields = previewShieldDamage(*state, damage, provenance, &context).value().appliedDamage;
		auto health = state->getHealth();
		health.damage(afterShields);
		return state->getCount() - health.getCount();
	};
	estimate.kills.min = casualties(estimate.damage.min);
	estimate.kills.max = estimate.damage.min == estimate.damage.max ? estimate.kills.min : casualties(estimate.damage.max);
}

int64_t bodyHealthLoss(int64_t appliedDamage, int64_t temporaryHealthBefore)
{
	if(temporaryHealthBefore < 0)
		throw std::invalid_argument("Negative prehit temporary Health");
	return std::max<int64_t>(0, appliedDamage - std::min(std::max<int64_t>(0, appliedDamage), temporaryHealthBefore));
}
}
