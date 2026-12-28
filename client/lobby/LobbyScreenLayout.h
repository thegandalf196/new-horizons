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
/// NH Options takes the slot beside Show Advanced Options. Extra Options moves
/// beside Random Map; network lobbies keep that slot for the chat toggle.
const Point NEW_HORIZONS_OPTIONS_BUTTON(619, 510);
const Point TOURNAMENT_BUTTON(619, 80);
const Point EXTRA_OPTIONS_BUTTON(619, 105);
const Point EXTRA_OPTIONS_BUTTON_WITH_CHAT(619, 485);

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
