/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
#include "../constants/Enumerations.h"
class IBonusBearer;
namespace battle
{
class Unit;
/// Paid direct recovery restores usable original casualties only on surviving stacks.
/// Temporary stacks retain ordinary wound healing and cannot create army survivors.
DLL_LINKAGE EHealLevel livingPermanentHealingLevel(const Unit & unit);
/// Reduce eligible, already capped body HP once. Prevented HP rounds down.
/// This neither probes capacity nor changes health/provenance or producer budgets.
/// Strongest eligible incoming coefficient; never sums separate sources.
DLL_LINKAGE int32_t healingReceivedReduction(const IBonusBearer & bearer);
DLL_LINKAGE int64_t receivedHealing(int64_t eligibleHealth, int32_t reductionBasisPoints);
}
