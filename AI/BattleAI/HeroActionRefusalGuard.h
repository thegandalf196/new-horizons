/* HeroActionRefusalGuard.h, part of VCMI engine; GPL v2.0 or later. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"

#include <mutex>
#include <optional>

/// Stops BattleAI from resubmitting a Hero Action the authority refused.
/// An accepted Hero Action is answered by StartAction. When the same stack is activated again in the
/// same round without one, the authority refused it and reactivated the stack; the unchanged
/// evaluation would choose the same action again, forever. That activation acts without a Hero Action.
class DLL_LINKAGE HeroActionRefusalGuard
{
public:
	struct Activation
	{
		BattleID battle;
		uint32_t stack = 0;
		int32_t round = 0;
		bool operator==(const Activation &) const = default;
	};

	/// Called at each activation before a Hero Action is considered. False after a refusal.
	bool allowed(const Activation & activation);
	/// Called just before a Hero Action is submitted: StartAction may arrive before the call returns.
	void submitting(const Activation & activation);
	/// Called when the evaluation submitted nothing after all.
	void notSubmitted();
	/// Called on every StartAction of the battle.
	void actionStarted(const BattleID & battle);

private:
	std::mutex mutex;
	std::optional<Activation> unconfirmed;
	std::optional<Activation> refused;
};
