/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::path
{
/// The pauses of the mover's way to `engagement.leg.from` at which moveStack resolves an Overwatch
/// shot or an obstacle: OVERWATCH blows and hazards. Returns why the move is one this does not
/// follow; empty when it is followed.
std::string describe(const CBattleInfoCallback & battle, const Unit & mover, Engagement & engagement);
}

VCMI_LIB_NAMESPACE_END
