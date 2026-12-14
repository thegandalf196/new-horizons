/*
 * DialogGateWaitTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../client/DialogGateWait.h"
#include "../../lib/ConditionalWait.h"

#include <atomic>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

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

namespace
{
// Hold the same lock as shutdown. Release it on timeout so a regression in
// cancellation can fail an assertion instead of hanging the entire suite.
template<typename Shutdown>
void terminateDialogGateLocked(std::unique_lock<std::mutex> & interfaceLock, Shutdown terminate)
{
	auto shutdown = std::async(std::launch::async, std::move(terminate));
	if(!finishes(shutdown))
	{
		interfaceLock.unlock();
		FAIL() << "shutdown tried to join a worker blocked on the interface lock";
	}
	shutdown.get();
}
}

TEST(DialogGateWaitTest, ShutdownWithAssemblyPromptOpenJoinsBeforeReleasingInterface)
{
	std::mutex interfaceMutex;
	ConditionalWait gate;
	std::promise<void> shown;
	auto opened = shown.get_future();
	std::promise<void> exited;
	auto workerExit = exited.get_future();
	std::atomic<bool> submitted = false;
	std::atomic<bool> nextShown = false;
	DialogGateWorker worker;
	std::unique_lock lock(interfaceMutex);
	ASSERT_TRUE(worker.enqueue(interfaceMutex, gate.terminationToken(), [&]
	{
		exited.set_value_at_thread_exit();
		EXPECT_TRUE(worker.isCurrentThread());
		gate.setBusy();
		shown.set_value();
		if(worker.waitForAnswer(std::nullopt, [] { return true; }).has_value())
			submitted = true;
	}));
	lock.unlock();
	ASSERT_TRUE(finishes(opened));
	lock.lock();
	EXPECT_TRUE(gate.isBusy());
	EXPECT_FALSE(worker.isCurrentThread());
	ASSERT_TRUE(worker.enqueue(interfaceMutex, gate.terminationToken(), [&] { nextShown = true; }));

	ASSERT_NO_FATAL_FAILURE(terminateDialogGateLocked(lock, [&] { gate.requestTermination(); }));
	EXPECT_EQ(workerExit.wait_for(0ms), std::future_status::ready);
	EXPECT_FALSE(submitted);
	EXPECT_FALSE(nextShown);
	EXPECT_FALSE(worker.enqueue(interfaceMutex, gate.terminationToken(), [] {}));
	gate.requestTermination(); // The quit path may end the same network twice.
}

TEST(DialogGateWaitTest, CancellingQuitDoesNotAnswerTheAssemblyPrompt)
{
	std::mutex interfaceMutex;
	ConditionalWait gate;
	std::promise<void> shown;
	auto opened = shown.get_future();
	std::promise<void> completed;
	auto done = completed.get_future();
	std::optional<bool> answer;
	bool open = true;
	bool submitted = false;
	DialogGateWorker worker;
	std::unique_lock lock(interfaceMutex);
	ASSERT_TRUE(worker.enqueue(interfaceMutex, gate.terminationToken(), [&]
	{
		gate.setBusy();
		shown.set_value();
		const auto confirmed = worker.waitForAnswer(answer, [&] { return open; });
		if(confirmed.has_value() && waitForDialogQuiet([] { return true; }, [&] { return gate.isBusy(); },
			[&] { return worker.waitForNextPoll(); }, 1ms))
			submitted = *confirmed;
		completed.set_value();
	}));
	lock.unlock();
	ASSERT_TRUE(finishes(opened));
	lock.lock();
	gate.setFree(); // Cancelling Quit frees the shared gate but leaves the question on the stack.
	lock.unlock();
	EXPECT_EQ(done.wait_for(300ms), std::future_status::timeout);
	lock.lock();
	open = false;
	answer = true;
	lock.unlock();
	ASSERT_TRUE(finishes(done));
	EXPECT_TRUE(submitted);
}

TEST(DialogGateWaitTest, DismissedPromptAndExplicitNoAreDistinct)
{
	DialogGateWorker worker;
	EXPECT_FALSE(worker.waitForAnswer(std::nullopt, [] { return false; }).has_value());
	EXPECT_EQ(worker.waitForAnswer(false, [] { return false; }), std::optional<bool>(false));
}

TEST(DialogGateWaitTest, ShutdownBeforeWorkerAcquiresInterfaceDiscardsThePrompt)
{
	std::mutex interfaceMutex;
	ConditionalWait gate;
	std::atomic<bool> shown = false;
	DialogGateWorker worker;
	std::unique_lock lock(interfaceMutex);
	ASSERT_TRUE(worker.enqueue(interfaceMutex, gate.terminationToken(), [&] { shown = true; }));
	ASSERT_NO_FATAL_FAILURE(terminateDialogGateLocked(lock, [&] { gate.requestTermination(); }));
	EXPECT_FALSE(shown);
}

TEST(DialogGateWaitTest, DestroyingTheGateAlsoCancelsTheWaitBeforeTheFirstPrompt)
{
	std::mutex interfaceMutex;
	std::promise<void> polling;
	auto started = polling.get_future();
	std::promise<void> exited;
	auto workerExit = exited.get_future();
	std::atomic<bool> shown = false;
	DialogGateWorker worker;
	auto gate = std::make_unique<ConditionalWait>();
	std::unique_lock lock(interfaceMutex);
	ASSERT_TRUE(worker.enqueue(interfaceMutex, gate->terminationToken(), [&]
	{
		exited.set_value_at_thread_exit();
		polling.set_value();
		if(waitForDialogQuiet([] { return true; }, [] { return true; }, [&] { return worker.waitForNextPoll(); }))
			shown = true;
	}));
	lock.unlock();
	ASSERT_TRUE(finishes(started));
	lock.lock();
	ASSERT_NO_FATAL_FAILURE(terminateDialogGateLocked(lock, [&] { gate.reset(); }));
	EXPECT_EQ(workerExit.wait_for(0ms), std::future_status::ready);
	EXPECT_FALSE(shown);
}

TEST(DialogGateWaitTest, CancelledQuietPollCannotCheckTheOwnerOrSubmitAnAnswer)
{
	int checks = 0;
	int polls = 0;
	EXPECT_FALSE(waitForDialogQuiet([&] { ++checks; return true; }, [] { return false; },
		[&] { ++polls; return false; }, 1h));
	EXPECT_EQ(checks, 1);
	EXPECT_EQ(polls, 1);
}

TEST(DialogGateWaitTest, TerminationStillInterruptsPacketWaits)
{
	ConditionalWait gate;
	gate.setBusy();
	auto packet = std::async(std::launch::async, [&] { gate.waitWhileBusy(); });
	EXPECT_EQ(packet.wait_for(50ms), std::future_status::timeout);
	gate.requestTermination();
	ASSERT_TRUE(finishes(packet));
	EXPECT_THROW(packet.get(), TerminationRequestedException);
	EXPECT_THROW(gate.waitWhileBusyFor(1ms), TerminationRequestedException);
}

TEST(DialogGateWaitTest, ReplacedInterfaceStopsWithoutRecheckingItsDialogs)
{
	bool current = true;
	int inspected = 0;
	EXPECT_FALSE(waitForDialogQuiet([&] { return current; }, [&] { ++inspected; return true; },
		[&] { current = false; return true; }));
	EXPECT_EQ(inspected, 1);
}

TEST(DialogGateWaitTest, AssemblyPromptsRunInOrderAndAnotherBatchCanStart)
{
	std::mutex interfaceMutex;
	ConditionalWait gate;
	std::vector<int> events;
	DialogGateWorker worker;
	std::unique_lock lock(interfaceMutex);
	for(int batch = 0; batch < 2; ++batch)
	{
		auto completed = std::make_shared<std::promise<void>>();
		auto done = completed->get_future();
		gate.setBusy();
		ASSERT_TRUE(worker.enqueue(interfaceMutex, gate.terminationToken(), [&, batch]
		{
			if(waitForDialogQuiet([] { return true; }, [&] { return gate.isBusy(); },
				[&] { return worker.waitForNextPoll(); }, 1ms))
				events.push_back(2 * batch);
		}));
		ASSERT_TRUE(worker.enqueue(interfaceMutex, gate.terminationToken(), [&, batch, completed]
		{
			events.push_back(2 * batch + 1);
			completed->set_value();
		}));
		lock.unlock();
		EXPECT_EQ(done.wait_for(50ms), std::future_status::timeout);
		lock.lock();
		gate.setFree();
		lock.unlock();
		ASSERT_TRUE(finishes(done));
		lock.lock();
	}
	gate.requestTermination();
	EXPECT_EQ(events, (std::vector<int>{0, 1, 2, 3}));
}
