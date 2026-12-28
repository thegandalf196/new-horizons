/*
 * NewHorizonsLobbyDefaults.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/ExtraOptionsInfo.h"

#include <optional>

class JsonNode;

/// The player's own default for the NH Options tab ("Use as default").
///
/// Pure rules only: what is stored, how a stored node is validated, and when a
/// new-game lobby applies or updates it. No widgets, settings files or network.
/// The stored node is `settings["newHorizons"]["lobbyDefaults"]`.
///
/// To add a match rule: add its field to Values, then extend capture(), apply(),
/// restoreBuiltIn(), read() and write() here and the schema entry in config/schemas/settings.json.
namespace newHorizonsLobbyDefaults
{
/// Stored neutral army size meaning "keep the map/installed percentage".
constexpr int NEUTRAL_ARMY_MAP_DEFAULT = 0;

/// The NH Options as the tab shows them. A default-constructed value is the
/// built-in configuration of a lobby that carries no request.
struct Values
{
	LeadershipMode leadershipMode = leadershipModes::DEFAULT;
	/// 1-100, or NEUTRAL_ARMY_MAP_DEFAULT.
	int neutralArmySizePercent = NEUTRAL_ARMY_MAP_DEFAULT;
	/// An explicit 50 is distinct from keeping a map's own growth rule.
	std::optional<int32_t> recruitmentGrowthPercent;
	bool governors = true;
	bool daysMarch = true;
	bool caravans = true;
	bool fogOfWar = ExtraOptionsInfo::FOG_OF_WAR_DEFAULT;

	bool operator==(const Values & other) const = default;
};

/// The options a lobby currently requests; an absent request reads as its built-in default.
Values capture(const ExtraOptionsInfo & info);

/// Request `values` in `info`. Options that already read as wanted keep their
/// request untouched, so a built-in default never becomes an explicit request.
void apply(const Values & values, ExtraOptionsInfo & info);

/// Drop every NH Options request, so each option reads as its built-in default
/// (Values{}); a map's own authored rule applies again where the map has one.
/// Options of the other lobby tabs and the tournament stay as they are.
void restoreBuiltIn(ExtraOptionsInfo & info);

/// True when every NH option already reads as its built-in default. The tournament belongs to the lobby's mode.
bool isBuiltIn(const ExtraOptionsInfo & info);

/// The stored default, or nothing when the player keeps none. Each unknown,
/// mistyped or out-of-range option falls back to its built-in default alone.
std::optional<Values> read(const JsonNode & stored);

/// Node to store while "Use as default" is checked.
JsonNode write(const Values & values);

/// Node to store when the player unchecks "Use as default".
JsonNode cleared();

/// Decides, for one new-game lobby of the host, what each lobby update requires.
/// The first update requests the stored default and the match of the lobby's mode; later updates keep the stored
/// default equal to the admitted options.
class LobbySession
{
	bool applied = false;
	/// The match of a lobby opened for a tournament.
	std::optional<tournament::Request> match;
	/// Options before our request; unchanged options mean the host has not answered yet.
	std::optional<Values> beforeRequest;

public:
	struct Step
	{
		/// Send this to the host.
		std::optional<ExtraOptionsInfo> request;
		/// Save this as the new stored default.
		std::optional<Values> store;
	};

	LobbySession() = default;
	explicit LobbySession(std::optional<tournament::Request> match) : match(std::move(match)) {}

	/// `current` is the lobby's admitted options, `stored` the result of read().
	Step update(const ExtraOptionsInfo & current, const std::optional<Values> & stored);
};
}
