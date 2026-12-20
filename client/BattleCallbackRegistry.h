/*
 * BattleCallbackRegistry.h, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once

#include <map>
#include <memory>
#include <vector>

// A battle callback lists a battle by the game state's raw BattleInfo pointer,
// which the game state frees when it applies BattleEnded. The battle must
// therefore leave every callback it started on before then. Recording each
// registration as it is made, and ending exactly that list, keeps start and
// finish symmetric however the set of callbacks is chosen (CClient also
// registers the spectator interface's own adventure callback, which is not
// one of its per-colour battle callbacks).
//
// Callbacks are held weakly: a callback released during the battle has no
// entry left to retire, and the registry must not extend its lifetime.
template<typename BattleKey, typename Callback>
class BattleCallbackRegistry
{
	std::map<BattleKey, std::vector<std::weak_ptr<Callback>>> registrations;

public:
	template<typename Info>
	void start(const BattleKey & battle, const std::shared_ptr<Callback> & callback, const Info * info)
	{
		callback->onBattleStarted(info);
		registrations[battle].push_back(callback);
	}

	// Ends the battle on every live callback it was started on, once each. The
	// record is detached first so a throwing callback cannot leave it behind.
	void finish(const BattleKey & battle)
	{
		auto node = registrations.extract(battle);
		if(node.empty())
			return;

		std::vector<std::shared_ptr<Callback>> ended;
		for(const auto & registered : node.mapped())
		{
			auto callback = registered.lock();
			if(!callback)
				continue;
			bool seen = false;
			for(const auto & previous : ended)
				seen = seen || previous == callback;
			if(seen)
				continue;
			ended.push_back(callback);
			callback->onBattleEnded(battle);
		}
	}

	bool tracks(const BattleKey & battle) const
	{
		return registrations.count(battle) != 0;
	}

	void clear()
	{
		registrations.clear();
	}
};
