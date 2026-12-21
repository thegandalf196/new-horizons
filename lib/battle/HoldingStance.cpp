/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HoldingStance.h"
#include "BeastAbility.h"
#include "Unit.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace holdingStance
{
bool holdsOnDefend(const battle::Unit & unit, bool movedThisActivation)
{
	return !movedThisActivation || beastAbility::has(unit, beastAbility::Ability::PATIENT_STALKERS);
}
}

VCMI_LIB_NAMESPACE_END
