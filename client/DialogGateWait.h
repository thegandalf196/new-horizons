/*
 * DialogGateWait.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include <chrono>

/// Waits on the packet thread until no dialog is shown.
///
/// A query-backed dialog (level-up, mastery, Command enhancement, reroll) is
/// released by a packet: QueryResolved or the replacing offer. Only the packet
/// thread can apply it, so that thread must never wait for such a dialog. The
/// condition is re-checked while waiting because the GUI thread may show a
/// queued query-backed dialog after the caller started waiting on another one.
///
/// @param gate provides waitWhileBusyFor(duration) -> bool, true once free
/// @param awaitsPacket true while the shown dialog can only be released by a packet
/// @param unlocked returns a guard that releases the interface lock for one wait
template<typename Gate, typename AwaitsPacket, typename Unlocked>
void waitWhileDialogShown(Gate & gate, const AwaitsPacket & awaitsPacket, const Unlocked & unlocked,
	std::chrono::milliseconds recheck = std::chrono::milliseconds(20))
{
	while(!awaitsPacket())
	{
		auto guard = unlocked();
		if(gate.waitWhileBusyFor(recheck))
			return;
	}
}
