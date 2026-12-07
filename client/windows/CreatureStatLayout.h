/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <array>
#include <cstddef>

namespace creatureStatLayout
{
enum class Stat : size_t
{
	ATTACK,
	DEFENCE,
	SHOTS,
	DAMAGE,
	HEALTH,
	HEALTH_LEFT,
	SPEED,
	INITIATIVE,
	RETALIATIONS,
	PHYSICAL_PROTECTION,
	MAGICAL_PROTECTION,
	MAGICAL_RESISTANCE,
	MANA,
	LEADERSHIP,
	LEADERSHIP_EFFICIENCY, // New Horizons only; the classic layout keeps its rows
	RANK,
	AFTER_LAST
};

inline constexpr size_t STAT_COUNT = static_cast<size_t>(Stat::AFTER_LAST);
inline constexpr int ROW_HEIGHT = 19;
inline constexpr int BONUS_ROW_HEIGHT = 59;
inline constexpr int BUTTON_PANEL_HEIGHT = 43;

/// `leadership` is false in No Leadership matches: the New Horizons layout then
/// omits the Leadership Cost and Efficiency rows and closes the gap.
constexpr size_t row(Stat stat, bool newHorizons, bool leadership = true)
{
	const auto index = static_cast<size_t>(stat);
	if(newHorizons)
		return !leadership && index > static_cast<size_t>(Stat::LEADERSHIP_EFFICIENCY) ? index - 2 : index;
	return index > static_cast<size_t>(Stat::LEADERSHIP_EFFICIENCY) ? index - 6
		: index >= static_cast<size_t>(Stat::MANA) ? index - 5 : index;
}

constexpr int iconY(Stat stat, bool newHorizons, bool leadership = true)
{
	constexpr std::array<int, 7> originalRows{31, 49, 69, 88, 107, 126, 144};
	const auto index = static_cast<size_t>(stat);
	return index < originalRows.size() ? originalRows[index]
		: 164 + (static_cast<int>(row(stat, newHorizons, leadership)) - 7) * ROW_HEIGHT;
}

constexpr int panelRows(bool newHorizons, bool rank, bool leadership = true)
{
	return (newHorizons ? (leadership ? 15 : 13) : 9) + (rank ? 1 : 0);
}

constexpr int panelHeight(bool newHorizons, bool rank, bool leadership = true)
{
	return 35 + panelRows(newHorizons, rank, leadership) * ROW_HEIGHT;
}
}
