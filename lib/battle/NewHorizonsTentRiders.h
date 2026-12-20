/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "TentRiderState.h"

namespace battle { class Unit; }
/// The Shaman's Yurt tonic: the only Tent effect its recipient carries.
namespace newHorizonsEquipment
{
DLL_LINKAGE const battle::TentRiderState & tentRiders(const battle::Unit & unit);
/// The tonic granted at this Supply; restorationPercent (100 plus hero specialties)
/// and the activation output percent scale both its share and its cap.
DLL_LINKAGE battle::TentRiderState tentTonicGrant(int supply, int outputPercent, int restorationPercent = 100);
/// Keeps the stronger share and the larger cap. Returns whether anything improved.
DLL_LINKAGE bool grantTentTonic(battle::TentRiderState & current, const battle::TentRiderState & grant);
/// HP an armed tonic restores after a melee strike that removed removedHP.
DLL_LINKAGE int64_t tentTonicRestoration(const battle::TentRiderState & tonic, int64_t removedHP);
}
