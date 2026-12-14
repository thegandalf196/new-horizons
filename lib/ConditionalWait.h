/*
 * ConditionalWait.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <condition_variable>
#include <stop_token>

class DLL_LINKAGE TerminationRequestedException : public std::exception
{
public:
	using exception::exception;
	~TerminationRequestedException() override;

	const char* what() const noexcept override
	{
		return "Thread termination requested";
	}
};

class DLL_LINKAGE InterruptionRequestedException : public std::exception
{
public:
	using exception::exception;
	~InterruptionRequestedException() override;

	const char* what() const noexcept override
	{
		return "Thread termination requested";
	}
};

class ThreadInterruption
{
	std::atomic<bool> interruptionRequested = false;

public:
	void interruptionPoint()
	{
		bool result = interruptionRequested.exchange(false);

		if (result)
			throw InterruptionRequestedException();
	}

	void interruptThread()
	{
		interruptionRequested.store(true);
	}

	void reset()
	{
		interruptionRequested.store(false);
	}
};

class ConditionalWait
{
	bool isBusyValue = false;
	std::stop_source termination;
	int activeWaiters = 0;
	std::condition_variable cond;
	std::condition_variable waitersExited;
	std::mutex mx;

	void set(bool value)
	{
		std::unique_lock lock(mx);
		isBusyValue = value;
	}

public:
	ConditionalWait() = default;

	~ConditionalWait()
	{
		// Defensive: if owner forgot to call requestTermination(), block destruction
		// until any waiter has actually exited waitWhileBusy(). Without this, the
		// waiter can race past notify_all and re-lock a destroyed mutex.
		requestTermination();
	}

	void setBusy()
	{
		set(true);
	}

	void setFree()
	{
		set(false);
		cond.notify_all();
	}

	/// Also stop workers that poll several UI conditions instead of blocking on this gate.
	std::stop_token terminationToken() const
	{
		return termination.get_token();
	}

	void requestTermination()
	{
		// Stop callbacks run synchronously. Never call one with the gate mutex held.
		termination.request_stop();
		std::unique_lock un(mx);
		isBusyValue = false;
		cond.notify_all();
		waitersExited.wait(un, [this]{ return activeWaiters == 0; });
	}

	bool isBusy()
	{
		std::unique_lock lock(mx);
		return isBusyValue;
	}

	void waitWhileBusy()
	{
		std::unique_lock un(mx);
		++activeWaiters;
		cond.wait(un, [this](){ return !isBusyValue;});

		const bool terminate = termination.stop_requested();
		if (--activeWaiters == 0)
			waitersExited.notify_all();

		if (terminate)
			throw TerminationRequestedException();
	}

	/// Bounded form for a waiter that must re-check its own conditions, such as a
	/// packet thread that may itself be needed to release the gate. True once free.
	template<typename Rep, typename Period>
	bool waitWhileBusyFor(const std::chrono::duration<Rep, Period> & limit)
	{
		std::unique_lock un(mx);
		++activeWaiters;
		const bool released = cond.wait_for(un, limit, [this](){ return !isBusyValue; });

		const bool terminate = termination.stop_requested();
		if (--activeWaiters == 0)
			waitersExited.notify_all();

		if (terminate)
			throw TerminationRequestedException();
		return released;
	}
};
