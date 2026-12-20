/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

class CGTownInstance;
class IGameInfoCallback;

/// Conflux's Elemental Nexus (special3): one weekly growth mode for the four Elemental lines.
namespace newHorizonsElementalNexus
{
/// Wire and save values; also the order of the town frames and the chooser.
enum class Mode : int8_t
{
	RAINBOW = 0,
	AIR,
	WATER,
	FIRE,
	EARTH
};

inline constexpr int MODE_COUNT = 5;
/// Rainbow adds this much to every Elemental line, in Heroes III growth units.
inline constexpr int RAINBOW_GROWTH = 1;
/// A focused mode adds this much to its own line.
inline constexpr int FOCUSED_GROWTH = 4;
/// Town animation frames per mode; mode N uses frames [N * FRAMES_PER_MODE, (N + 1) * FRAMES_PER_MODE).
inline constexpr int FRAMES_PER_MODE = 20;

inline constexpr std::array<Mode, MODE_COUNT> allModes = {Mode::RAINBOW, Mode::AIR, Mode::WATER, Mode::FIRE, Mode::EARTH};

inline bool validModeValue(int value)
{
	return value >= 0 && value < MODE_COUNT;
}

/// Saved per town. The mode starts as Rainbow; lastChangeWeek is the absolute week of the last change.
struct State
{
	Mode mode = Mode::RAINBOW;
	int32_t lastChangeWeek = -1;

	bool operator==(const State &) const = default;

	bool isDefault() const
	{
		return mode == Mode::RAINBOW && lastChangeWeek == -1;
	}

	void validate() const
	{
		if(!validModeValue(static_cast<int>(mode)) || lastChangeWeek < -1)
			throw std::runtime_error("Invalid Elemental Nexus state");
	}

	template<typename Handler> void serialize(Handler & h)
	{
		h & mode;
		h & lastChangeWeek;
		validate();
	}
};

/// The Nexus belongs to Conflux towns and works once built.
DLL_LINKAGE bool isBuilt(const CGTownInstance & town);
/// The Elemental line (Air, Water, Fire or Earth) a creature belongs to in this town, if any.
DLL_LINKAGE std::optional<Mode> elementalLine(const CGTownInstance & town, CreatureID creature);
/// Weekly growth bonus of the given mode for a creature of this town, whether or not the Nexus is built.
DLL_LINKAGE int modeGrowth(const CGTownInstance & town, Mode mode, CreatureID creature);
/// Weekly growth bonus of the town's current mode, whether or not the Nexus is built (AI prospects).
DLL_LINKAGE int prospectiveGrowth(const CGTownInstance & town, CreatureID creature);
/// The absolute week index used by the once-per-week switch.
DLL_LINKAGE int32_t currentWeek(const IGameInfoCallback & callback);
/// Whether the town has already changed its mode during the given week.
DLL_LINKAGE bool changedThisWeek(const CGTownInstance & town, int32_t week);
/// Empty when the change is legal, otherwise the reason it is refused.
DLL_LINKAGE std::string refusal(const CGTownInstance & town, PlayerColor player, Mode requested, int32_t week);
/// Text identifier of the mode's display name.
DLL_LINKAGE std::string modeNameTextId(Mode mode);
}
