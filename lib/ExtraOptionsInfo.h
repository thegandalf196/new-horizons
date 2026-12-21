/*
 * ExtraOptionsInfo.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include "LeadershipMode.h"

#include <array>
#include <cstdint>
#include <optional>

struct DLL_LINKAGE ExtraOptionsInfo
{
	bool cheatsAllowed = true;
	bool unlimitedReplay = false;
	/// if set, client stores every received netpack on disk so the whole game can be replayed later
	bool recordGame = false;
	/// Fresh-world request only; absence retains the authored map/default rule.
	std::optional<int32_t> neutralArmySizePercent;
	/// Only live lobby packets carry this request. Saved games already store
	/// the effective recruitment percentage in the map's game settings.
	static constexpr std::array<int32_t, 3> RECRUITMENT_GROWTH_CHOICES{50, 75, 100};
	std::optional<int32_t> recruitmentGrowthPercent;
	/// Fresh-world Leadership mode request; absence means leadershipModes::DEFAULT (Hard).
	/// The host captures the admitted mode into the world before initialization.
	std::optional<LeadershipMode> leadershipMode;
	/// Fresh-world Governors request; absence keeps the authored map/installed rule (On).
	/// The host captures it into the map's Governors setting before map objects initialize.
	std::optional<bool> governors;
	/// Fresh-world Day's March request; absence means the default (on, the rule of
	/// every earlier save). The host captures it into the world before initialization.
	std::optional<bool> daysMarch;
	/// Fresh-world Caravans request; absence keeps the installed rule (on). The host
	/// captures it into the world's caravan settings during initialization.
	std::optional<bool> caravans;

	void validateNeutralArmySize() const;
	void validateRecruitmentGrowth() const;
	/// Refuses a Leadership mode outside the known set.
	void validateLeadershipMode() const;
	LeadershipMode requestedLeadershipMode() const { return leadershipMode.value_or(leadershipModes::DEFAULT); }
	static bool governorsFromWire(int32_t value);
	bool requestedDaysMarch() const { return daysMarch.value_or(true); }
	bool requestedCaravans() const { return caravans.value_or(true); }

	bool operator == (const ExtraOptionsInfo & other) const = default;

	template <typename Handler>
	void serialize(Handler &h)
	{
		if(h.saving)
		{
			validateNeutralArmySize();
			validateLeadershipMode();
		}
		if(!h.saving)
			recruitmentGrowthPercent.reset();
		h & cheatsAllowed;
		h & unlimitedReplay;
		h & recordGame;
		h & neutralArmySizePercent;
		if(!h.saving) validateNeutralArmySize();
		std::optional<int32_t> leadershipWire;
		if(h.saving && leadershipMode)
			leadershipWire = leadershipModes::toWire(*leadershipMode);
		h & leadershipWire;
		if(!h.saving)
			leadershipMode = leadershipWire ? std::optional(leadershipModes::fromWire(*leadershipWire)) : std::nullopt;
		std::optional<int32_t> governorsWire;
		if(h.saving && governors)
			governorsWire = *governors ? 1 : 0;
		h & governorsWire;
		if(!h.saving)
			governors = governorsWire ? std::optional(governorsFromWire(*governorsWire)) : std::nullopt;
		h & daysMarch;
		h & caravans;
	}
};
