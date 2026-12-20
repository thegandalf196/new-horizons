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
	RANGED_ATTACK, // New Horizons with the Resistance rules: a shooter's second Attack row
	RANGE, // New Horizons only: Maximum Range / Full-Strength Range, below Shots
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

/// The New Horizons window lists only the rows a creature uses, in this order.
inline constexpr std::array<Stat, STAT_COUNT> NEW_HORIZONS_ORDER{
	Stat::ATTACK, Stat::RANGED_ATTACK, Stat::DEFENCE, Stat::SHOTS, Stat::RANGE, Stat::DAMAGE, Stat::HEALTH, Stat::HEALTH_LEFT,
	Stat::SPEED, Stat::INITIATIVE, Stat::RETALIATIONS, Stat::PHYSICAL_PROTECTION, Stat::MAGICAL_PROTECTION,
	Stat::MAGICAL_RESISTANCE, Stat::MANA, Stat::LEADERSHIP, Stat::LEADERSHIP_EFFICIENCY, Stat::RANK};

inline constexpr size_t NO_ROW = static_cast<size_t>(-1);

/// The New Horizons rows: each stat in use takes the next row; one not in use
/// takes none, so no blank row is left between them.
constexpr std::array<size_t, STAT_COUNT> newHorizonsRows(const std::array<bool, STAT_COUNT> & used)
{
	std::array<size_t, STAT_COUNT> rows{};
	rows.fill(NO_ROW);
	size_t next = 0;
	for(const auto stat : NEW_HORIZONS_ORDER)
		if(used[static_cast<size_t>(stat)])
			rows[static_cast<size_t>(stat)] = next++;
	return rows;
}

/// The top of the icon of a row of the panel.
constexpr int rowIconY(size_t row)
{
	constexpr std::array<int, 7> originalRows{31, 49, 69, 88, 107, 126, 144};
	return row < originalRows.size() ? originalRows[row] : 164 + (static_cast<int>(row) - 7) * ROW_HEIGHT;
}

constexpr int iconY(Stat stat, bool newHorizons, bool leadership = true)
{
	return rowIconY(row(stat, newHorizons, leadership));
}

/// `extraRows` makes room for a creature that uses more rows than the panel
/// normally holds: a shooter in battle, or one that also casts.
constexpr int panelRows(bool newHorizons, bool rank, bool leadership = true, int extraRows = 0)
{
	return (newHorizons ? (leadership ? 15 : 13) : 9) + (rank ? 1 : 0) + extraRows;
}

constexpr int panelHeight(bool newHorizons, bool rank, bool leadership = true, int extraRows = 0)
{
	return 35 + panelRows(newHorizons, rank, leadership, extraRows) * ROW_HEIGHT;
}
}
