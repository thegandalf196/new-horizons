/* HeroActionRefusalGuard.cpp, part of VCMI engine; GPL v2.0 or later. */
#include "StdInc.h"
#include "HeroActionRefusalGuard.h"

bool HeroActionRefusalGuard::allowed(const Activation & activation)
{
	std::lock_guard lock(mutex);
	if(unconfirmed == activation)
		refused = activation;
	unconfirmed.reset();
	return refused != activation;
}

void HeroActionRefusalGuard::submitting(const Activation & activation)
{
	std::lock_guard lock(mutex);
	unconfirmed = activation;
}

void HeroActionRefusalGuard::notSubmitted()
{
	std::lock_guard lock(mutex);
	unconfirmed.reset();
}

void HeroActionRefusalGuard::actionStarted(const BattleID & battle)
{
	std::lock_guard lock(mutex);
	if(unconfirmed && unconfirmed->battle == battle)
		unconfirmed.reset(); // The authority accepted it.
}
