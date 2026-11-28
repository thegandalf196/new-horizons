/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace newHorizonsHydraKeeper
{
DLL_LINKAGE bool active(const CBattleInfoCallback &, const battle::Unit &);
DLL_LINKAGE int64_t healing(const CBattleInfoCallback &, const battle::Unit &);
}
