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

	// An assembly prompt already passed the stricter gate below under this
	// lock. showYesNoDialog must not drop it again for a packet-thread wait.
	if(artifactController->currentAssemblyWorker())
		return;

	waitWhileDialogShown(*showingDialog, [this]{ return dialogAwaitsPacket(); },
		[]{ return vstd::makeUnlockGuard(ENGINE->interfaceMutex); });
}

bool CPlayerInterface::waitWhileAnyDialog(const CPlayerInterface * expected)
{
	const auto current = [expected] { return expected && GAME && GAME->interface() == expected; };
	if(ENGINE->amIGuiThread())
		return current();

	return waitForDialogQuiet(current, [expected]
	{
		return expected->showingDialog->isBusy() || !expected->dialogs.empty() || CClient::applyingPack();
	}, [expected]
	{
		if(auto * worker = expected->artifactController->currentAssemblyWorker())
			return worker->waitForNextPoll();

		auto unlockInterface = vstd::makeUnlockGuard(ENGINE->interfaceMutex);
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		return true;
	});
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
