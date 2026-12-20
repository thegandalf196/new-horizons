/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/CStack.h"
#include "../../lib/battle/CUnitState.h"
namespace battleResults
{
/// Return a detached source-species view for post-battle accounting while a
/// replacement form is active. Result projection must not change the live
/// battle stack's form or health.
inline std::shared_ptr<battle::CUnitState> acquireOriginalFormState(const CStack & stack)
{
	if(!stack.hasBattleForm())
		return {};

	auto state = stack.acquireState();
	state->endBattleForm();
	return state;
}

}
