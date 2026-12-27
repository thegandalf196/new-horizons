/*
 * StartingResourcesPanel.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../gui/CIntObject.h"
#include "../../lib/DifficultyChoices.h"

class CAnimImage;
class CLabel;
class CToggleGroup;

/// The lower box of the difficulty card: five steps of starting resources, and what the player gets from the chosen one.
class StartingResourcesPanel : public CIntObject
{
	/// Wood, Mercury, Ore, Sulfur, Crystal, Gems and Gold, as the amounts are shown.
	static constexpr size_t AMOUNTS = 7;

	std::shared_ptr<CLabel> title;
	std::shared_ptr<CToggleGroup> steps;
	std::array<std::shared_ptr<CAnimImage>, AMOUNTS> icons;
	std::array<std::shared_ptr<CLabel>, AMOUNTS> amounts;
	std::array<difficultyChoices::Allowance, static_cast<size_t>(EStartingResources::COUNT)> allowances;

	void createSteps(bool selectable);
	void createAmounts();

public:
	/// `position` is the top left corner of the box, inside the parent.
	StartingResourcesPanel(const Point & position, bool selectable);

	void addCallback(const std::function<void(EStartingResources)> & onChosen);

	/// Shows this step; `only` also greys out the others, as for a saved game.
	void setChoice(EStartingResources choice, bool only);
	/// No scenario is shown.
	void clear();
};
