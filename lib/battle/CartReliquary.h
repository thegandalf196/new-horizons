/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
#include <set>
class IBattleState;
class CBattleInfoCallback;
namespace newHorizonsCartEffects
{
/// All updates in one originating event are committed before this sorted fold.
DLL_LINKAGE void resolveDestroyed(IBattleState & state, const CBattleInfoCallback & battle,
	const std::set<uint32_t> & candidates);
}
