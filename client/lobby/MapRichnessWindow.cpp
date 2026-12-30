/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MapRichnessWindow.h"

#include "../gui/Shortcut.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace
{
constexpr int WIDTH = 600;
constexpr int MARGIN = 22;
constexpr int FIRST_ROW = 80;
constexpr int ROW = 34;
constexpr int FIRST_COLUMN = 160;
constexpr int COLUMN = 84;
constexpr int FOOTER = 44;

/// Levels of the same rank stand in the same column. The column also numbers the button in its group, which keeps
/// negative numbers for itself.
int columnOf(rmg::RichnessLevel level)
{
	return static_cast<int>(level) - static_cast<int>(rmg::RichnessLevel::NONE);
}

rmg::RichnessLevel levelIn(int column)
{
	return static_cast<rmg::RichnessLevel>(column + static_cast<int>(rmg::RichnessLevel::NONE));
}

std::string richnessText(const std::string & key)
{
	return LIBRARY->generaltexth->translate("vcmi.mapRichness." + key);
}
}

MapRichnessWindow::MapRichnessWindow(const rmg::MapRichness & current, const rmg::MapRichness & usual, const rmg::RichnessRules & rules, Accept accept)
	: CWindowObject(BORDERED)
	, chosen(current)
{
	OBJECT_CONSTRUCTION;
	const auto & rows = rmg::MapRichness::rows();
	pos.w = WIDTH;
	pos.h = FIRST_ROW + static_cast<int>(rows.size()) * ROW + FOOTER;
	updateShadow();
	center();
	backgroundTexture = std::make_shared<FilledTexturePlayerColored>(Rect(0, 0, pos.w, pos.h));
	backgroundTexture->setPlayerColor(PlayerColor(1));
	labels.push_back(std::make_shared<CLabel>(pos.w / 2, 24, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, richnessText("title")));
	labels.push_back(std::make_shared<CLabel>(pos.w / 2, 50, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, richnessText("explanation")));

	int y = FIRST_ROW;
	for(const auto & row : rows)
	{
		addRow(row, rules, y);
		y += ROW;
	}
	select(chosen);

	const int buttonsY = pos.h - 44;
	const auto defaultName = richnessText("default");
	buttonDefault = std::make_shared<CButton>(Point(MARGIN, buttonsY), AnimationPath::builtin("settingsWindow/button100"),
		CButton::tooltip(defaultName, richnessText("default.help")), [this, usual]() { select(usual); });
	buttonDefault->setTextOverlay(defaultName, FONT_SMALL, Colors::WHITE);
	buttonOk = std::make_shared<CButton>(Point(pos.w / 2 - 72, buttonsY), AnimationPath::builtin("IOKAY"), CButton::tooltip(),
		[this, accept]()
		{
			// Closing may destroy this window, so the answer is taken out of it first.
			const auto answer = chosen;
			const auto deliver = accept;
			close();
			deliver(answer);
		}, EShortcut::GLOBAL_ACCEPT);
	buttonCancel = std::make_shared<CButton>(Point(pos.w / 2 + 8, buttonsY), AnimationPath::builtin("ICANCEL"), CButton::tooltip(),
		[this]() { close(); }, EShortcut::GLOBAL_CANCEL);
}

void MapRichnessWindow::addRow(const rmg::MapRichness::Row & row, const rmg::RichnessRules & rules, int y)
{
	const auto name = richnessText(row.name);
	const auto help = "{" + name + "}\n\n" + richnessText(row.name + ".help");
	labels.push_back(std::make_shared<CLabel>(MARGIN, y, FONT_SMALL, ETextAlignment::CENTERLEFT, Colors::YELLOW, name, FIRST_COLUMN - MARGIN - 6));
	helps.push_back(std::make_shared<LRClickableAreaWText>(Rect(MARGIN, y - 16, FIRST_COLUMN - MARGIN - 6, 32), name, help));
	auto group = std::make_shared<CToggleGroup>(nullptr);
	for(const auto & [level, levelName] : row.levels)
	{
		const int column = columnOf(level);
		const auto text = richnessText("level." + levelName);
		auto button = std::make_shared<CToggleButton>(Point(FIRST_COLUMN + column * COLUMN, y - 16), AnimationPath::builtin("buttonBlue80"),
			CButton::tooltip(name + ": " + text, help));
		button->setTextOverlay(text, FONT_SMALL, Colors::WHITE);
		button->block(!rules.allows(row.option, level));
		group->addToggle(column, button);
	}
	group->addCallback([this, option = row.option](int column) { chosen.set(option, levelIn(column)); });
	groups[row.option] = group;
}

void MapRichnessWindow::select(const rmg::MapRichness & richness)
{
	for(const auto & [option, group] : groups)
		group->setSelected(columnOf(richness.get(option)));
}
