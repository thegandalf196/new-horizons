/*
 * HeroStatRowLayout.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include <array>
#include <cstddef>

/// New Horizons hero window: one row of five compact cells (Leadership, Mana,
/// Regen, Movement, Vision) under the Specialty/Experience row. The generated
/// background and the window's widgets share these coordinates.
namespace heroStatRow
{
enum Cell : std::size_t { LEADERSHIP, MANA, REGEN, MOVEMENT, VISION, COUNT };

struct Geometry
{
	int x;
	int width;
	int iconWidth; // icon drawn ICON_HEIGHT high; text column starts after it
};

constexpr int LEFT = 12;
constexpr int TOP = 136;
constexpr int WIDTH = 420;
constexpr int HEIGHT = 38;
constexpr int ICON_HEIGHT = 20;
constexpr int LABEL_Y = TOP + 2;
constexpr int VALUE_Y = TOP + 18;
/// The skills panel starts right below this single row.
constexpr int SKILLS_TOP = TOP + HEIGHT + 6;

// Widths fit the widest usual label/value in the original small font
// ("Leadership", "200 / 200 +1"); longer values fall back to the tiny font.
// The last cell keeps a few pixels between "Vision" and the equipment panel.
constexpr std::array<Geometry, COUNT> CELLS = {{
	{LEFT, 88, 20}, {100, 76, 23}, {176, 78, 23}, {254, 100, 20}, {354, 78, 27}}};
/// No Leadership matches omit the Leadership cell; the other four span the row.
constexpr std::array<Geometry, COUNT> CELLS_WITHOUT_LEADERSHIP = {{
	{LEFT, 0, 0}, {LEFT, 100, 23}, {112, 100, 23}, {212, 120, 20}, {332, 100, 27}}};
constexpr const std::array<Geometry, COUNT> & cells(bool leadership) { return leadership ? CELLS : CELLS_WITHOUT_LEADERSHIP; }

}

/// Top band of the New Horizons hero window: four primary columns, then Morale,
/// Luck, Siege and Supply cells of equal width ending at the hero-list strip (728).
namespace heroHeaderRow
{
constexpr int TOP = 12;
constexpr int HEIGHT = 76;
constexpr int PRIMARY_LEFT = 236;
constexpr int PRIMARY_WIDTH = 69;
constexpr int CELL_LEFT = PRIMARY_LEFT + 4 * PRIMARY_WIDTH; // 512
constexpr int CELL_WIDTH = 54;
enum Cell : int { MORALE, LUCK, SIEGE, SUPPLY, CELL_COUNT };
constexpr int primaryLeft(std::size_t column) { return PRIMARY_LEFT + static_cast<int>(column) * PRIMARY_WIDTH; }
constexpr int primaryCenter(std::size_t column) { return primaryLeft(column) + PRIMARY_WIDTH / 2; }
constexpr int cellLeft(Cell cell) { return CELL_LEFT + static_cast<int>(cell) * CELL_WIDTH; }
constexpr int cellCenter(Cell cell) { return cellLeft(cell) + CELL_WIDTH / 2; }
static_assert(cellLeft(SUPPLY) + CELL_WIDTH == 728, "the header row ends at the hero-list strip");
}

namespace heroStatRow
{
constexpr int iconLeft(Cell cell, bool leadership = true) { return cells(leadership)[cell].x + 3; }
constexpr int iconTop() { return TOP + (HEIGHT - ICON_HEIGHT) / 2; }
constexpr int textLeft(Cell cell, bool leadership = true)
{
	return iconLeft(cell, leadership) + cells(leadership)[cell].iconWidth + 1;
}
constexpr int textWidth(Cell cell, bool leadership = true)
{
	return cells(leadership)[cell].x + cells(leadership)[cell].width - 1 - textLeft(cell, leadership);
}
constexpr int textCenter(Cell cell, bool leadership = true)
{
	return textLeft(cell, leadership) + textWidth(cell, leadership) / 2;
}

static_assert(CELLS[VISION].x + CELLS[VISION].width == LEFT + WIDTH, "Cells span the row");
static_assert(CELLS_WITHOUT_LEADERSHIP[VISION].x + CELLS_WITHOUT_LEADERSHIP[VISION].width == LEFT + WIDTH,
	"Cells without Leadership span the row");
}
