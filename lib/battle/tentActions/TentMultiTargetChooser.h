/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "TentActionPlan.h"
#include "../BattleAction.h"
#include <optional>

namespace tentActions
{
/// Automatic / AI / Quick Combat action selection for slice-C2 multi-target Tents.
DLL_LINKAGE std::optional<BattleAction> chooseMultiTargetAction(const Context & context);
}
