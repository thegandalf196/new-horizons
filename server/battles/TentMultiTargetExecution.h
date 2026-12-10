/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/Destination.h"
#include "../../lib/battle/tentActions/TentActionPlan.h"

class CGameHandler;

namespace tentActions
{
/// Validate and execute a slice-C2 multi-target Tent action on the server.
bool executeMultiTarget(CGameHandler & handler, const Context & context, const battle::Target & target);
}
