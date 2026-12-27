/*
 * DifficultyCard.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../gui/CIntObject.h"

class CLabel;
class CPicture;
class CToggleGroup;
class StartingResourcesPanel;
enum class EMapDifficulty : uint8_t;
struct StartInfo;

/// The whole difficulty of a match in one widget: map difficulty, chess pieces (how the computer
/// plays), rating, and the starting resources under the pieces. It draws its own background and
/// sends the choices of the player to the host, so a screen only places it and calls show().
class DifficultyCard : public CIntObject
{
public:
	enum class Mode
	{
		CHOOSE, // new game: every piece and step can be chosen
		READ_ONLY, // running game
		ONLY_CHOSEN // saved game: the other pieces and steps are greyed out
	};

private:
	Mode mode;
	std::shared_ptr<CPicture> background;
	std::shared_ptr<CLabel> mapDifficultyTitle;
	std::shared_ptr<CLabel> mapDifficulty;
	std::shared_ptr<CLabel> playTitle;
	std::shared_ptr<CLabel> ratingTitle;
	std::shared_ptr<CLabel> rating;
	std::shared_ptr<CToggleGroup> pieces;
	std::shared_ptr<StartingResourcesPanel> startingResources;

	void createLabels();
	void createPieces();

public:
	/// `position` is the top left corner of the boxes, inside the parent.
	DifficultyCard(const Point & position, Mode mode);

	void show(const StartInfo & start, EMapDifficulty ofMap);
	/// No scenario is chosen.
	void clear();
};
