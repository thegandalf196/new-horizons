/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BattleAction.h"
#include <optional>
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace newHorizonsEquipment
{
/// Shared automatic policy uses the same legal treatment preview as manual targeting.
DLL_LINKAGE std::optional<BattleAction> chooseTentTreatment(
	const CBattleInfoCallback & battle, const battle::Unit * healer);
}
