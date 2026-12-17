/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "IBattleInfoCallback.h"

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
class CStack;
namespace battle { class Unit; }

/// What one ordinary ranged action deals: the shooter fires every shot of its
/// volley at the same target, the way the server resolves the shot.
namespace rangedVolley
{
/// The shots fired at once: the shooter's ranged attacks and its hero's extra
/// shots, limited by the shots it has left.
DLL_LINKAGE int shots(const CBattleInfoCallback & battle, const CStack & shooter);
/// One shot's estimate summed over the volley. The damage stops at what the
/// target has left, because no shot follows once the target is destroyed; the
/// kills are those of the summed damage.
DLL_LINKAGE DamageEstimation total(const battle::Unit & target, const DamageEstimation & oneShot, int shots);
}

VCMI_LIB_NAMESPACE_END
