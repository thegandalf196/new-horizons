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
class CButton;
class CLabel;
class LRClickableArea;

/// One box of the difficulty card: an arrow line for the starting resources of one kind of player,
/// with the amounts of the chosen step under it. Where it stands is for the card to decide.
class StartingResourcesPanel : public CIntObject
{
	/// Wood, Mercury, Ore, Sulfur, Crystal, Gems and Gold, as the amounts are shown.
	static constexpr size_t AMOUNTS = 7;

	EResourceOwner owner;
	/// What each step gives.
	std::array<ResourceSet, static_cast<size_t>(EStartingResources::COUNT)> given;
	std::shared_ptr<CLabel> title;
	std::shared_ptr<CLabel> stepName;
	/// Absent when nothing can be chosen.
	std::shared_ptr<CButton> previous;
	std::shared_ptr<CButton> next;
	std::array<std::shared_ptr<CAnimImage>, AMOUNTS> icons;
	std::array<std::shared_ptr<CLabel>, AMOUNTS> amounts;
	/// Right-click on anything but the arrows, which have the same help.
	std::vector<std::shared_ptr<LRClickableArea>> helpAreas;

	void createLine(bool selectable);
	void createAmounts();
	void createHelp();
	/// Asks the host for the step before or after the one it has.
	void change(int direction);

public:
	/// `position` is the top left corner of the box, inside the parent.
	StartingResourcesPanel(const Point & position, EResourceOwner owner, bool selectable);

	void setChoice(EStartingResources choice);
	/// A match from before the choice: what these players started with is not recorded.
	void setAsSaved();
	/// No scenario is shown.
	void clear();
};
