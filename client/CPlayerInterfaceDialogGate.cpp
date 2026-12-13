/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CPlayerInterface.h"
#include "Client.h"
#include "DialogGateWait.h"
#include "GameEngine.h"
#include "GameInstance.h"
#include "../lib/ConditionalWait.h"
#include "../lib/UnlockGuard.h"

// Waiting for the shown dialog. Every caller holds the interface lock, which also guards the dialog queue.

void CPlayerInterface::waitWhileDialog()
{
	if (ENGINE->amIGuiThread())
	{
		// Network/event callbacks can arrive while the GUI owns the interface
		// mutex.  Blocking here would deadlock the frame that is responsible for
		// closing the current dialog; the normal dialog pump will make progress
		// after this callback returns.
		return;
	}

	waitWhileDialogShown(*showingDialog, [this]{ return dialogAwaitsPacket(); },
		[]{ return vstd::makeUnlockGuard(ENGINE->interfaceMutex); });
}

bool CPlayerInterface::waitWhileAnyDialog(const CPlayerInterface * expected)
{
	if(ENGINE->amIGuiThread())
		return expected && GAME->interface() == expected;
	// A queued dialog counts as shown, and a pack being applied may be about to show one: the
	// server can already hold a level-up query whose pack waits behind an animation. The quiet
	// spell covers the gaps between queued packs and between the offers of a chain of level-ups.
	constexpr auto quietSpell = std::chrono::milliseconds(250);
	auto quietSince = std::chrono::steady_clock::now();
	for(;;)
	{
		// The game may have ended while the lock was released; nothing of the old interface may be touched then.
		if(!expected || GAME->interface() != expected)
			return false;
		if(expected->showingDialog->isBusy() || !expected->dialogs.empty() || CClient::applyingPack())
			quietSince = std::chrono::steady_clock::now();
		else if(std::chrono::steady_clock::now() - quietSince >= quietSpell)
			return true;
		auto unlockInterface = vstd::makeUnlockGuard(ENGINE->interfaceMutex);
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
}

bool CPlayerInterface::dialogAwaitsPacket() const
{
	return !dialogs.empty() && dialogs.front().state == PendingDialog::State::AwaitingQueryResolution;
}

void CPlayerInterface::waitForAllDialogs()
{
	if (!makingTurn)
		return;
	if (ENGINE->amIGuiThread())
		return; // The GUI event loop must remain free to drain the dialog queue.

	// A query-backed dialog leaves the queue only through a packet this thread applies.
	while(!dialogs.empty() && !dialogAwaitsPacket())
	{
		auto unlockInterface = vstd::makeUnlockGuard(ENGINE->interfaceMutex);
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	waitWhileDialog();
}
