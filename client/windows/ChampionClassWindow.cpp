/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ChampionClassWindow.h"

#include "ChampionClassPresentation.h"
#include "InfoWindows.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/TextAlignment.h"
#include "../gui/WindowHandler.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../../lib/entities/hero/ChampionClasses.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/MetaString.h"

namespace
{
constexpr int CHAMPION_WINDOW_MARGIN = 20;
constexpr int CARD_WIDTH = 250;
constexpr int CARD_HEIGHT = 190;
constexpr int CARD_GAP = 12;
constexpr int CARD_TOP = 78;
constexpr int CHAMPION_WINDOW_WIDTH = 2 * CHAMPION_WINDOW_MARGIN + 2 * CARD_WIDTH + CARD_GAP;
constexpr int BUTTON_TOP = CARD_TOP + CARD_HEIGHT + 12;
constexpr int CHAMPION_WINDOW_HEIGHT = BUTTON_TOP + 44;

const ColorRGBA CHAMPION_UNSELECTED_CARD_FILL(0, 0, 0, 0);
const ColorRGBA CHAMPION_SELECTED_CARD_FILL(0, 0, 0, 70);
const ColorRGBA CHAMPION_CARD_FRAME(123, 97, 57);
}

/// One class: a click marks it.
class ChampionClassCard : public CIntObject
{
	std::string help;
	std::function<void()> onSelect;
	std::shared_ptr<TransparentFilledRectangle> frame;
	std::shared_ptr<TransparentFilledRectangle> selectedFrame;
	std::vector<std::shared_ptr<CIntObject>> elements;

public:
	ChampionClassCard(const newHorizonsHeroes::ChampionClass & champion, const Point & position, std::function<void()> select)
		: CIntObject(LCLICK | SHOW_POPUP, position)
		, help(championClassPresentation::help(champion))
		, onSelect(std::move(select))
	{
		OBJECT_CONSTRUCTION;
		pos.w = CARD_WIDTH;
		pos.h = CARD_HEIGHT;
		const Rect area(0, 0, CARD_WIDTH, CARD_HEIGHT);
		frame = std::make_shared<TransparentFilledRectangle>(area, CHAMPION_UNSELECTED_CARD_FILL, CHAMPION_CARD_FRAME);
		selectedFrame = std::make_shared<TransparentFilledRectangle>(area, CHAMPION_SELECTED_CARD_FILL, Colors::YELLOW);
		constexpr int ICON = static_cast<int>(championClassPresentation::IconSize::LARGE);
		elements.push_back(championClassPresentation::icon(champion, Point((CARD_WIDTH - ICON) / 2, 10), championClassPresentation::IconSize::LARGE));
		elements.push_back(std::make_shared<CLabel>(CARD_WIDTH / 2, ICON + 26, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW,
			championClassPresentation::name(champion), CARD_WIDTH - 12));
		constexpr int TEXT_TOP = ICON + 44;
		elements.push_back(std::make_shared<CMultiLineLabel>(Rect(10, TEXT_TOP, CARD_WIDTH - 20, CARD_HEIGHT - TEXT_TOP - 6), FONT_SMALL,
			ETextAlignment::TOPCENTER, Colors::WHITE, championClassPresentation::description(champion)));
		setSelected(false);
	}

	void setSelected(bool on)
	{
		frame->setEnabled(!on);
		selectedFrame->setEnabled(on);
		redraw();
	}

	void clickPressed(const Point & cursorPosition) override
	{
		onSelect();
	}

	void showPopupWindow(const Point & cursorPosition) override
	{
		CRClickPopup::createAndPush(help);
	}
};

ChampionClassWindow::ChampionClassWindow(const CGHeroInstance & hero, QueryID choice, std::function<int(int)> submit)
	: CWindowObject(BORDERED)
	, choice(choice)
	, state(choice.getNum())
	, submit(std::move(submit))
{
	OBJECT_CONSTRUCTION;
	addUsedEvents(KEYBOARD);
	pos.w = CHAMPION_WINDOW_WIDTH;
	pos.h = CHAMPION_WINDOW_HEIGHT;
	const auto & rules = *hero.getChampionClassRules();
	elements.push_back(std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, CHAMPION_WINDOW_WIDTH, CHAMPION_WINDOW_HEIGHT)));
	elements.push_back(std::make_shared<CLabel>(CHAMPION_WINDOW_WIDTH / 2, 22, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW,
		GAME->translator().translate("new-horizons.championClass.title")));
	MetaString prompt;
	prompt.appendTextID("new-horizons.championClass.prompt");
	prompt.replaceTokenTextID("%HERO%", hero.getNameTextID());
	prompt.replaceTokenNumber("%LEVEL%", rules.level);
	elements.push_back(std::make_shared<CMultiLineLabel>(Rect(CHAMPION_WINDOW_MARGIN, 38, CHAMPION_WINDOW_WIDTH - 2 * CHAMPION_WINDOW_MARGIN, 34), FONT_SMALL,
		ETextAlignment::CENTER, Colors::WHITE, prompt.toString(&GAME->translator())));
	for(size_t i = 0; i < cards.size(); ++i)
		cards[i] = std::make_shared<ChampionClassCard>(rules.classes[i],
			Point(CHAMPION_WINDOW_MARGIN + static_cast<int>(i) * (CARD_WIDTH + CARD_GAP), CARD_TOP), [this, i]() { select(static_cast<int>(i)); });
	confirm = std::make_shared<CButton>(Point((CHAMPION_WINDOW_WIDTH - heroChoiceButtons::WIDTH) / 2, BUTTON_TOP), AnimationPath::builtin("IOKAY"),
		CButton::tooltip("", GAME->translator().translate("new-horizons.championClass.confirm.help")),
		[this]() { confirmSelection(); }, EShortcut::GLOBAL_ACCEPT);
	refresh();
	updateShadow();
	center();
}

void ChampionClassWindow::refresh()
{
	for(size_t i = 0; i < cards.size(); ++i)
		cards[i]->setSelected(state.selected() == static_cast<int>(i));
	confirm->block(state.isWaiting() || state.selected() < 0);
	redraw();
}

void ChampionClassWindow::select(int index)
{
	if(state.select(index))
		refresh();
}

void ChampionClassWindow::keyPressed(EShortcut key)
{
	if(key == EShortcut::MOVE_LEFT)
		select(0);
	if(key == EShortcut::MOVE_RIGHT)
		select(1);
}

void ChampionClassWindow::confirmSelection()
{
	if(!state.beginSubmission())
		return;
	state.submitted(submit(state.selected()));
	refresh();
}

void ChampionClassWindow::requestApplied(uint32_t requestID, bool success)
{
	if(state.requestApplied(requestID, success))
		refresh(); // Refused: nothing is marked and the player chooses again.
}

void ChampionClassWindow::queryResolved(QueryID query)
{
	state.queryResolved(query.getNum());
	close();
}

void ChampionClassWindow::close()
{
	if(state.canClose(ENGINE->windows().isTopWindow(this)))
		CWindowObject::close();
}
