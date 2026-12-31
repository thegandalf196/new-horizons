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

class CButton;
class CLabel;
class LRClickableArea;

/// One line of the difficulty card: the starting resources of one kind of player, chosen with arrows.
/// Its help lists what each step gives. Where it stands is for the card to decide.
class StartingResourcesPanel : public CIntObject
{
	EResourceOwner owner;
	/// Empty while no step is known.
	std::optional<EStartingResources> shown;
	std::shared_ptr<CLabel> title;
	std::shared_ptr<CLabel> stepName;
	/// Absent when nothing can be chosen.
	std::shared_ptr<CButton> previous;
	std::shared_ptr<CButton> next;
	/// Right-click on anything but the arrows, which have the same help.
	std::vector<std::shared_ptr<LRClickableArea>> helpAreas;

	void createLine(bool selectable);
	void createHelp();
	/// Asks the host for a richer (1) or poorer (-1) step than the one it has.
	void change(int direction);
	void show(std::optional<EStartingResources> choice, const std::string & name);

public:
	/// `position` is the top left corner of the box, inside the parent.
	StartingResourcesPanel(const Point & position, EResourceOwner owner, bool selectable);

	void setChoice(EStartingResources choice);
	/// A match from before the choice: what these players started with is not recorded.
	void setAsSaved();
	/// No scenario is shown.
	void clear();
};
