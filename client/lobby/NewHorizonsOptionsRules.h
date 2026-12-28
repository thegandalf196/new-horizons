/*
 * NewHorizonsOptionsRules.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "NewHorizonsOptionsRows.h"

/// The New Horizons match rules a player can choose, one row each. The Options window of a new game
/// and the scenario information of a running game show the same rows.
///
/// To add a match rule, add its ExtraOptionsInfo request field, a row here, its place in both of
/// them, and its field in NewHorizonsLobbyDefaults so that "Use as default" remembers it.
namespace newHorizonsOptionsRules
{
NewHorizonsSliderRow::Definition leadership();
NewHorizonsSliderRow::Definition neutralArmies();
NewHorizonsSliderRow::Definition recruitmentGrowth();
NewHorizonsToggleRow::Definition townDevelopment();
NewHorizonsToggleRow::Definition march();
NewHorizonsToggleRow::Definition caravans();
NewHorizonsToggleRow::Definition fogOfWar();
}
