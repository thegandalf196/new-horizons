/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include "BattleSide.h"
#include <vector>
class CBattleInfoCallback;
class CGHeroInstance;
namespace battle { class Unit; }

/// The stacks that recover at the start of a round (BonusType::WOUNDED_STACKS_MENDING).
/// The server and the battle AI use the same plan.
namespace roundMending
{
struct Mend
{
	const battle::Unit * unit = nullptr;
	/// Never more than the stack misses.
	int64_t health = 0;
};
/// Health of the whole stack as it entered the battle, and what it misses of that now.
DLL_LINKAGE int64_t fullHealth(const battle::Unit & unit);
DLL_LINKAGE int64_t missingHealth(const battle::Unit & unit);
/// The living stacks of the side that lost the largest share of their full Health, the most wounded first.
/// A destroyed stack stays destroyed.
DLL_LINKAGE std::vector<Mend> plan(const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero);
}
