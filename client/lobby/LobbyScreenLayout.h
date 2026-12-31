/*
 * LobbyScreenLayout.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../widgets/Images.h"

#include <memory>
#include <vector>

namespace lobbyScreenLayout
{
/// Two rows of buttons stand on the scenario card: a wide one at the left and a narrow one at the right.
/// Choosing the map uses the upper row, and the description covers the place of the lower one.
/// Everywhere else the lower row is used, and the upper place shows the size of the map in words.
const Point UPPER_LEFT(411, 80);
const Point UPPER_RIGHT(619, 80);
const Point LOWER_LEFT(411, 105);
const Point LOWER_RIGHT(619, 105);
const Point CHAT_ON_MAP_STEP(619, 108); ///< in the heading line of the description
constexpr int FULL_WIDTH = 336; ///< both places of a row together
const Point MAIN_BUTTON(411, 535);
const Point BACK_BUTTON(581, 535);

inline void centerScenarioSelection(const std::vector<CIntObject *> & children, const std::shared_ptr<CPicture> & background)
{
	const Point contentOffset(19, 0);
	for(CIntObject * child : children)
	{
		if(!child || child == background.get())
			continue;

		child->moveBy(contentOffset);
	}
}
}
