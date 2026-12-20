/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

VCMI_LIB_NAMESPACE_BEGIN

namespace battle
{
class Unit;
}

/// Whether a unit's Defend is a Holding stance. A unit that has not moved this activation
/// always holds; Patient Stalkers (Handling of Hazardous Beasts) lets Fortress creatures hold
/// after moving too. The server's Defend sites and the pack visitor ask here, so the stance
/// the client shows is the one the server applied.
namespace holdingStance
{
DLL_LINKAGE bool holdsOnDefend(const battle::Unit & unit, bool movedThisActivation);
}

VCMI_LIB_NAMESPACE_END
