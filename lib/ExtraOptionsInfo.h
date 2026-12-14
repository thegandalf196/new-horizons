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
	/// Fresh-world Leadership mode request; absence means the default (Soft).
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
	void validateNeutralArmySizeSerialization(bool supported) const;
	/// An older format cannot carry a non-default request; refuse before any prefix.
	void validateLeadershipModeSerialization(bool supported) const;
	LeadershipMode requestedLeadershipMode() const { return leadershipMode.value_or(leadershipModes::DEFAULT); }
	/// An older format cannot carry a Governors-off request; refuse before any prefix.
	void validateGovernorsSerialization(bool supported) const;
	static bool governorsFromWire(int32_t value);
	/// An older format cannot carry Day's March off; refuse before any prefix.
	void validateDaysMarchSerialization(bool supported) const;
	bool requestedDaysMarch() const { return daysMarch.value_or(true); }
	/// An older format cannot carry a Caravans-off request; refuse before any prefix.
	void validateCaravansSerialization(bool supported) const;
	bool requestedCaravans() const { return caravans.value_or(true); }

	bool operator == (const ExtraOptionsInfo & other) const = default;

	template <typename Handler>
	void serialize(Handler &h)
	{
		if(h.saving)
			validateNeutralArmySizeSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_START_OPTION));
		if(h.saving)
			validateLeadershipModeSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_MODES));
		if(h.saving)
			validateGovernorsSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS_OPTION));
		if(h.saving)
			validateDaysMarchSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_DAYS_MARCH_OPTION));
		if(h.saving)
			validateCaravansSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_CARAVANS_OPTION));
		if(!h.saving)
			recruitmentGrowthPercent.reset();
		h & cheatsAllowed;
		h & unlimitedReplay;
		if(h.hasFeature(Handler::Version::GAME_REPLAY_RECORDING))
			h & recordGame;
		else
			recordGame = false;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_NEUTRAL_ARMY_START_OPTION))
		{
			h & neutralArmySizePercent;
			if(!h.saving) validateNeutralArmySize();
		}
		else if(!h.saving)
			neutralArmySizePercent.reset();
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_MODES))
		{
			std::optional<int32_t> wire;
			if(h.saving && leadershipMode)
				wire = leadershipModes::toWire(*leadershipMode);
			h & wire;
			if(!h.saving)
				leadershipMode = wire ? std::optional(leadershipModes::fromWire(*wire)) : std::nullopt;
		}
		else if(!h.saving)
			leadershipMode.reset();
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNORS_OPTION))
		{
			std::optional<int32_t> wire;
			if(h.saving && governors)
				wire = *governors ? 1 : 0;
			h & wire;
			if(!h.saving)
				governors = wire ? std::optional(governorsFromWire(*wire)) : std::nullopt;
		}
		else if(!h.saving)
			governors.reset();
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_DAYS_MARCH_OPTION))
			h & daysMarch;
		else if(!h.saving)
			daysMarch.reset();
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_CARAVANS_OPTION))
			h & caravans;
		else if(!h.saving)
			caravans.reset();
	}
};
