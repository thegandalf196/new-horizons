/*
 * DialogGateWait.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>
#include <utility>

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
		[[maybe_unused]] auto guard = unlocked();
		if(gate.waitWhileBusyFor(recheck))
			return;
	}
}

/// Worker prompts also wait for queued dialogs and packets that can open one.
/// A quiet interval covers the gaps between consecutive level-up offers. A
/// cancelled poll may return without the interface lock, so do not recheck.
template<typename Current, typename Busy, typename NextPoll>
bool waitForDialogQuiet(const Current & current, const Busy & busy, const NextPoll & nextPoll,
	std::chrono::milliseconds quietSpell = std::chrono::milliseconds(250))
{
	auto quietSince = std::chrono::steady_clock::now();
	while(current())
	{
		if(busy())
			quietSince = std::chrono::steady_clock::now();
		else if(std::chrono::steady_clock::now() - quietSince >= quietSpell)
			return true;
		if(!nextPoll())
			return false;
	}
	return false;
}

/// Serializes a player's assembly prompts. Both enqueue and gate termination
/// run with the interface mutex held. A stopped worker must therefore be able
/// to exit without ever acquiring (or reacquiring) that mutex.
class DialogGateWorker final
{
	using Prompt = std::function<void()>;
	std::deque<Prompt> prompts;
	bool running = false;
	std::jthread worker;
	std::optional<std::stop_callback<std::function<void()>>> onTermination;

	// Only the worker touches these while it is running.
	std::unique_lock<std::mutex> access;
	std::stop_token stop;
	std::condition_variable_any wake;
	std::mutex sleepMutex;

	bool pause()
	{
		std::unique_lock lock(sleepMutex);
		wake.wait_for(lock, stop, std::chrono::milliseconds(10), [] { return false; });
		return !stop.stop_requested();
	}

	bool acquire()
	{
		while(!stop.stop_requested())
		{
			if(access.try_lock())
				return true;
			if(!pause())
				return false;
		}
		return false;
	}

	void run(std::mutex & interfaceMutex, std::stop_token token)
	{
		stop = token;
		access = std::unique_lock(interfaceMutex, std::defer_lock);
		if(!acquire())
			return;
		while(!prompts.empty())
		{
			auto prompt = std::move(prompts.front());
			prompts.pop_front();
			prompt();
			if(!access.owns_lock()) // Cancelled during a poll. Touch no more UI state.
				return;
		}
		running = false;
		access.unlock();
	}

	void stopAndJoin()
	{
		if(worker.joinable())
		{
			worker.request_stop();
			worker.join();
		}
		running = false;
		prompts.clear();
	}

public:
	~DialogGateWorker()
	{
		stopAndJoin();
	}

	bool enqueue(std::mutex & interfaceMutex, std::stop_token termination, Prompt prompt)
	{
		if(termination.stop_requested())
			return false;
		if(!onTermination)
			onTermination.emplace(termination, [this] { stopAndJoin(); });
		if(!running)
		{
			// The previous batch released the lock. Join before reusing its access state.
			if(worker.joinable())
				worker.join();
			worker = std::jthread([this, &interfaceMutex](std::stop_token token) { run(interfaceMutex, token); });
			running = true;
		}
		prompts.push_back(std::move(prompt));
		return true;
	}

	bool isCurrentThread() const
	{
		return running && worker.get_id() == std::this_thread::get_id();
	}

	/// Another dialog (e.g. Quit) can release the shared gate without answering
	/// our question. Read a recorded answer even if the window has already closed.
	template<typename Open>
	std::optional<bool> waitForAnswer(const std::optional<bool> & answer, const Open & open)
	{
		while(!answer.has_value())
			if(!open() || !waitForNextPoll())
				return std::nullopt;
		return answer;
	}

	/// False means cancellation: immediately unwind without accessing the interface.
	bool waitForNextPoll()
	{
		access.unlock();
		return pause() && acquire();
	}
};
