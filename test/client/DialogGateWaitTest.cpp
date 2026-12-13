/*
 * DialogGateWaitTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../client/DialogGateWait.h"
#include "../../lib/ConditionalWait.h"

#include <atomic>
#include <future>

namespace
{
using namespace std::chrono_literals;

/// The packet thread of the client: it owns the interface lock and waits for dialogs to close.
class PacketThread
{
public:
	ConditionalWait gate;
	std::atomic<bool> awaitsPacket = false;
	std::atomic<int> unlockedWaits = 0;

	std::future<void> wait()
	{
		return std::async(std::launch::async, [this]
		{
			waitWhileDialogShown(gate, [this]{ return awaitsPacket.load(); }, [this]{ return ++unlockedWaits; }, 5ms);
		});
	}
};

bool finishes(std::future<void> & waiter)
{
	return waiter.wait_for(5s) == std::future_status::ready;
}
}

TEST(DialogGateWaitTest, OrdinaryDialogBlocksUntilThePlayerClosesIt)
{
	PacketThread thread;
	thread.gate.setBusy();
	auto waiter = thread.wait();
	EXPECT_EQ(waiter.wait_for(100ms), std::future_status::timeout);
	thread.gate.setFree();
	EXPECT_TRUE(finishes(waiter));
}

TEST(DialogGateWaitTest, NoDialogDoesNotWait)
{
	PacketThread thread;
	auto waiter = thread.wait();
	EXPECT_TRUE(finishes(waiter));
}

// The reported hang: a captured-artifact packet arrived while the level-up window
// was open. The window is closed by QueryResolved, which only this thread applies.
TEST(DialogGateWaitTest, DialogReleasedByAPacketNeverBlocksThePacketThread)
{
	PacketThread thread;
	thread.gate.setBusy();
	thread.awaitsPacket = true;
	auto waiter = thread.wait();
	EXPECT_TRUE(finishes(waiter));
	EXPECT_EQ(thread.unlockedWaits, 0);
	EXPECT_TRUE(thread.gate.isBusy());
}

// The GUI thread shows a queued level-up as soon as the information window that the
// packet thread waits for is closed; the gate turns busy again before the waiter wakes.
TEST(DialogGateWaitTest, QueryDialogShownWhileWaitingReleasesThePacketThread)
{
	PacketThread thread;
	thread.gate.setBusy();
	auto waiter = thread.wait();
	EXPECT_EQ(waiter.wait_for(100ms), std::future_status::timeout);
	thread.awaitsPacket = true; // the gate itself never becomes free
	EXPECT_TRUE(finishes(waiter));
	EXPECT_TRUE(thread.gate.isBusy());
}

TEST(DialogGateWaitTest, BoundedWaitReportsWhetherTheGateWasReleased)
{
	ConditionalWait gate;
	EXPECT_TRUE(gate.waitWhileBusyFor(1ms));
	gate.setBusy();
	EXPECT_FALSE(gate.waitWhileBusyFor(1ms));
	gate.setFree();
	EXPECT_TRUE(gate.waitWhileBusyFor(1ms));
}
