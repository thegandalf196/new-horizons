/*
 * BattleCallbackRegistryTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "../BattleCallbackRegistry.h"

#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{
void require(bool condition, const char * message)
{
	if(!condition)
		throw std::runtime_error(message);
}

struct Info
{
	int location = 0;
};

// Mirrors CBattleCallback: a battle lists a raw info pointer until it is ended,
// and starting or ending out of order throws.
struct Callback
{
	std::map<int, const Info *> active;
	int ended = 0;

	void onBattleStarted(const Info * info)
	{
		require(active.emplace(info->location, info).second, "Battle started twice on one callback");
	}

	void onBattleEnded(int battle)
	{
		require(active.erase(battle) == 1, "Battle ended on a callback that does not list it");
		++ended;
	}
};

using Registry = BattleCallbackRegistry<int, Callback>;

// The spectator crash: the battle was started on a callback outside the
// per-colour table (the spectator interface's own callback). Finishing must
// reach it as well, so nothing lists the soon-to-be-freed info.
void finishReachesEveryStartedCallback()
{
	Registry registry;
	Info info{7};
	auto attacker = std::make_shared<Callback>();
	auto neutral = std::make_shared<Callback>();
	auto spectatorInterface = std::make_shared<Callback>();
	auto bystander = std::make_shared<Callback>();
	registry.start(7, attacker, &info);
	registry.start(7, neutral, &info);
	registry.start(7, spectatorInterface, &info);

	registry.finish(7);
	require(attacker->active.empty() && neutral->active.empty() && spectatorInterface->active.empty(),
		"Every callback the battle started on must stop listing it");
	require(attacker->ended == 1 && neutral->ended == 1 && spectatorInterface->ended == 1,
		"Each callback is ended exactly once");
	require(bystander->ended == 0, "A callback the battle never started on is untouched");
	require(!registry.tracks(7), "A finished battle leaves no record");
}

void finishIsScopedToOneBattle()
{
	Registry registry;
	Info first{1};
	Info second{2};
	auto shared = std::make_shared<Callback>();
	registry.start(1, shared, &first);
	registry.start(2, shared, &second);

	registry.finish(1);
	require(shared->active.size() == 1 && shared->active.count(2) == 1, "Another ongoing battle stays listed");
	require(registry.tracks(2), "Another ongoing battle stays recorded");
	registry.finish(2);
	require(shared->active.empty(), "The second battle ends on its own finish");
}

void releasedCallbackIsSkipped()
{
	Registry registry;
	Info info{3};
	auto kept = std::make_shared<Callback>();
	auto released = std::make_shared<Callback>();
	std::weak_ptr<Callback> watch = released;
	registry.start(3, kept, &info);
	registry.start(3, released, &info);
	released.reset();
	require(watch.expired(), "The registry must not keep a released callback alive");

	registry.finish(3);
	require(kept->active.empty(), "Live callbacks still end after another was released");
}

void unknownAndRepeatedFinishAreHarmless()
{
	Registry registry;
	Info info{4};
	auto callback = std::make_shared<Callback>();
	registry.finish(99);
	registry.start(4, callback, &info);
	registry.finish(4);
	registry.finish(4);
	require(callback->ended == 1, "A repeated finish must not end a battle twice");
}

void throwingCallbackLeavesNoRecord()
{
	Registry registry;
	Info info{5};
	auto callback = std::make_shared<Callback>();
	registry.start(5, callback, &info);
	callback->active.clear(); // simulate an out-of-band end
	bool thrown = false;
	try
	{
		registry.finish(5);
	}
	catch(const std::runtime_error &)
	{
		thrown = true;
	}
	require(thrown, "An inconsistent callback must surface its error");
	require(!registry.tracks(5), "The record is detached before ending callbacks");
}
}

int main()
{
	try
	{
		finishReachesEveryStartedCallback();
		finishIsScopedToOneBattle();
		releasedCallbackIsSkipped();
		unknownAndRepeatedFinishAreHarmless();
		throwingCallbackLeavesNoRecord();
		std::cout << "Battle callback registry: all checks passed\n";
		return 0;
	}
	catch(const std::exception & error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
