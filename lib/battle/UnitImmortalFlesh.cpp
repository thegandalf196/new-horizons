/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "UnitImmortalFlesh.h"
#include "BeastAbility.h"
#include "Unit.h"
#include "UnitShieldState.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace immortalFlesh
{
int64_t restoration(const battle::Unit & unit, int64_t creatureHealthLost, int64_t topCreatureMissing,
	const battle::DamageContext * context)
{
	if(creatureHealthLost <= 0 || !unit.alive() || unit.getCount() <= 0)
		return 0;
	if(context && context->damageClass == battle::DamageClass::HEALTH_COST)
		return 0;
	if(!beastAbility::has(unit, beastAbility::Ability::IMMORTAL_FLESH))
		return 0;
	// Never more than this instance took: a top creature already wounded before the hit (a
	// Polymorph keeps total Health) must not end higher than it started, which a battle form
	// treats as an impossible gain.
	return std::min(creatureHealthLost, std::max<int64_t>(0, topCreatureMissing));
}
}

VCMI_LIB_NAMESPACE_END
