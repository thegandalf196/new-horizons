/*
 * ExchangeWindowLayout.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "HeroStatRowLayout.h"

/// New Horizons hero exchange window: two hero panels facing each other across a
/// column of transfer buttons. The generated background and the window's widgets
/// share these coordinates. A panel is laid out for the left hero; the right
/// hero's panel mirrors the position of each block, never the order inside it.
namespace exchangeLayout
{
constexpr int WIDTH = 1172;
constexpr int HEIGHT = 670;
/// Native 14px frame and 8px shadow on each side, as the hero window.
constexpr int MIN_VIEWPORT_WIDTH = WIDTH + 2 * (14 + 8);
constexpr int MIN_VIEWPORT_HEIGHT = HEIGHT + 2 * (14 + 8);

constexpr int MARGIN = 12;
constexpr int PANEL_WIDTH = 520;
constexpr int CENTER_LEFT = MARGIN + PANEL_WIDTH;
constexpr int CENTER_WIDTH = WIDTH - 2 * CENTER_LEFT;
constexpr int panelLeft(int side) { return side == 0 ? MARGIN : WIDTH - MARGIN - PANEL_WIDTH; }
/// Left edge, in window coordinates, of a block placed at `x` (panel coordinates, left hero) with width `w`.
constexpr int blockLeft(int side, int x, int w) { return panelLeft(side) + (side == 0 ? x : PANEL_WIDTH - x - w); }

// Header: portrait, name and class; then four primary columns.
constexpr int HEADER_TOP = 12;
constexpr int HEADER_HEIGHT = 76;
constexpr int NAME_BLOCK_WIDTH = 216;
constexpr int PRIMARY_LEFT = 224;
constexpr int PRIMARY_WIDTH = 74;
static_assert(PRIMARY_LEFT + 4 * PRIMARY_WIDTH == PANEL_WIDTH, "the primary columns end at the panel edge");

// Second line: Specialty, Experience, then Morale and Luck cells.
constexpr int LINE2_TOP = HEADER_TOP + HEADER_HEIGHT;
constexpr int LINE_HEIGHT = 44;
constexpr int SPECIALTY_WIDTH = 136;
constexpr int EXPERIENCE_LEFT = 142;
constexpr int EXPERIENCE_WIDTH = 278;
constexpr int CELL_LEFT = heroStatRow::WIDTH;
constexpr int CELL_WIDTH = (PANEL_WIDTH - CELL_LEFT) / 2;
static_assert(CELL_LEFT + 2 * CELL_WIDTH == PANEL_WIDTH, "the small cells end at the panel edge");

// Third line: the hero window's stat row, then Siege and Supply cells.
constexpr int STAT_TOP = LINE2_TOP + LINE_HEIGHT + 4;
constexpr int STAT_HEIGHT = heroStatRow::HEIGHT;
/// Offset that moves a hero window stat-row coordinate into the exchange panel.
constexpr int STAT_SHIFT_Y = STAT_TOP - heroStatRow::TOP;

// Body: skills on the outer side, equipment towards the centre.
constexpr int BODY_TOP = STAT_TOP + STAT_HEIGHT + 6;
constexpr int SKILLS_WIDTH = 222;
constexpr int SKILL_ROW_TOP = BODY_TOP + 18;
constexpr int SKILL_ROW_HEIGHT = 38;
constexpr int SKILL_ROWS = 8;
constexpr int SKILL_NAME_WIDTH = 120;
constexpr int PERK_SLOT_WIDTH = 32;
constexpr int SKILL_BUTTONS_TOP = SKILL_ROW_TOP + SKILL_ROWS * SKILL_ROW_HEIGHT + 8;
/// The native equipment panel (HeroScr4 304,15 296x390): doll and backpack strip.
constexpr int EQUIPMENT_LEFT = 224;
constexpr int EQUIPMENT_WIDTH = 296;
constexpr int EQUIPMENT_HEIGHT = 390;
constexpr int EQUIPMENT_SOURCE_X = 304;
constexpr int EQUIPMENT_SOURCE_Y = 15;
static_assert(EQUIPMENT_LEFT + EQUIPMENT_WIDTH == PANEL_WIDTH, "equipment faces the centre column");

// Army row and status bar.
constexpr int ARMY_TOP = BODY_TOP + EQUIPMENT_HEIGHT + 6;
constexpr int ARMY_HEIGHT = 64;
constexpr int ARMY_SLOT_PITCH = 66;
constexpr int ARMY_SLOT_WIDTH = 58;
constexpr int ARMY_SLOTS = 7;
constexpr int ARMY_WIDTH = ARMY_SLOTS * ARMY_SLOT_PITCH - (ARMY_SLOT_PITCH - ARMY_SLOT_WIDTH);
constexpr int STATUS_TOP = HEIGHT - 20;
static_assert(ARMY_TOP + ARMY_HEIGHT <= STATUS_TOP - 4, "the army row stays above the status bar");

// Transfer buttons in the centre column.
constexpr int TRANSFER_BUTTON_WIDTH = 48;
constexpr int TRANSFER_BUTTON_HEIGHT = 30;
}
