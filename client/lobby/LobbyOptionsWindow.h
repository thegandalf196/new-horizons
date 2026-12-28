/*
 * LobbyOptionsWindow.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../windows/CWindowObject.h"

class CButton;
class CLabel;
class CToggleButton;
class CToggleGroup;
class FilledTexturePlayerColored;
class NewHorizonsOptionsRow;
class OptionsTabBase;
class TransparentFilledRectangle;
struct StartInfo;

/// A page made of rows.
class LobbyOptionsRowsPage final : public CIntObject
{
	std::vector<std::shared_ptr<NewHorizonsOptionsRow>> rows;

public:
	template<typename Row, typename... Definition>
	void add(const Point & position, Definition... definition);
	void refresh(const StartInfo & start, bool editable);
};

/// Every option of a match except its map, players and difficulty, in one window: NH Options, Extra Options, and
/// Turns and Timers. One "Use as default" and one "Restore defaults" serve all pages. Changes go to the host at once.
/// A battle has only the Extra Options.
class LobbyOptionsWindow final : public CWindowObject
{
	enum class Page
	{
		NEW_HORIZONS,
		EXTRA,
		TURNS
	};

	std::shared_ptr<FilledTexturePlayerColored> backgroundTexture;
	std::shared_ptr<TransparentFilledRectangle> panel;
	std::shared_ptr<CLabel> title;
	std::map<Page, std::shared_ptr<CToggleButton>> tabButtons;
	std::shared_ptr<CToggleGroup> tabs;
	std::shared_ptr<LobbyOptionsRowsPage> newHorizonsPage;
	std::shared_ptr<LobbyOptionsRowsPage> extraPage;
	std::shared_ptr<OptionsTabBase> turnsPage;
	std::shared_ptr<OptionsTabBase> simultaneousTurns; ///< on the same page, when offered
	std::shared_ptr<NewHorizonsOptionsRow> defaultsRow;
	std::shared_ptr<CButton> buttonRestore;
	std::shared_ptr<CButton> buttonOk;

	static std::string pageName(Page page);
	void createTabs();
	void createNewHorizonsPage();
	void createExtraPage();
	void createFooter();
	void redrawAll();
	void showPage(Page page);

public:
	LobbyOptionsWindow();

	/// Shows what the lobby has now.
	void refresh();
	/// The same for the window that is open, if any.
	static void refreshOpened();
};
