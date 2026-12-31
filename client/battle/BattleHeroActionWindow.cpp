/*
 * BattleHeroActionWindow.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "BattleHeroActionWindow.h"
#include "BattleInterface.h"
#include "BattleActionsController.h"
#include "ConsecratedArmsPrayerFlow.h"
#include "NewHorizonsOrderPresentation.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../gui/WindowHandler.h"
#include "../gui/Shortcut.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "render/Canvas.h"
#include "../render/Colors.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CPlayerBattleCallback.h"

using namespace newHorizonsOrderPresentation;

std::string HeroCommandUI::name(HeroCommand command)
{
	return newHorizonsOrderPresentation::name(command);
}

namespace
{
// Bevel colours shared with the generated New Horizons hero window panels.
const ColorRGBA ordersPanelShade(45, 31, 20);
const ColorRGBA ordersPanelLight(174, 139, 82);
const ColorRGBA ordersPanelInner(99, 72, 43);
const ColorRGBA unavailableOrderTitle(150, 140, 120);

constexpr Point orderTileSize(154, 132);
constexpr int orderTileStride = 162;
constexpr int orderTilesLeft = 22;
constexpr int stanceTilesTop = 94;
constexpr int orderTilesTop = 250;
constexpr int orderTitleBand = 20;
constexpr int orderIconSize = 64;
constexpr int ordersStatusBarHeight = 26;
}

BattleOrderPanel::BattleOrderPanel(const Rect & area, const std::string & title)
	: CIntObject(0, area.topLeft())
{
	pos.w = area.w;
	pos.h = area.h;
	setRedrawParent(true);
	OBJECT_CONSTRUCTION;
	if(!title.empty())
		titleLabel = std::make_shared<CLabel>(pos.w / 2, orderTitleBand / 2 + 1, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, title);
}

void BattleOrderPanel::setState(State next)
{
	if(state == next)
		return;
	state = next;
	if(titleLabel)
		titleLabel->setColor(state == State::UNAVAILABLE ? unavailableOrderTitle : Colors::YELLOW);
	// The frame sits beneath the icon and the texts, so repaint the whole window.
	redraw();
}

void BattleOrderPanel::showAll(Canvas & to)
{
	const Rect r = pos;
	// Recess: darkened leather inside a shade-over-light bevel, like the hero window's panels.
	to.drawColorBlended(Rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), ColorRGBA(0, 0, 0, state == State::UNAVAILABLE ? 150 : state == State::ACTIVE ? 40 : 96));
	if(titleLabel)
	{
		to.drawColorBlended(Rect(r.x + 2, r.y + 2, r.w - 4, orderTitleBand - 2), ColorRGBA(0, 0, 0, 72));
		to.drawLine(Point(r.x + 2, r.y + orderTitleBand), Point(r.x + r.w - 3, r.y + orderTitleBand), ordersPanelInner, ordersPanelInner);
	}
	to.drawLine(Point(r.x, r.y), Point(r.x + r.w - 1, r.y), ordersPanelShade, ordersPanelShade);
	to.drawLine(Point(r.x, r.y), Point(r.x, r.y + r.h - 1), ordersPanelShade, ordersPanelShade);
	to.drawLine(Point(r.x, r.y + r.h - 1), Point(r.x + r.w - 1, r.y + r.h - 1), ordersPanelLight, ordersPanelLight);
	to.drawLine(Point(r.x + r.w - 1, r.y), Point(r.x + r.w - 1, r.y + r.h - 1), ordersPanelLight, ordersPanelLight);
	to.drawBorder(Rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), state == State::ACTIVE ? Colors::METALLIC_GOLD : ordersPanelInner);
	if(state == State::ACTIVE)
		to.drawBorder(Rect(r.x + 2, r.y + 2, r.w - 4, r.h - 4), Colors::YELLOW);
	CIntObject::showAll(to);
}

BattleHeroActionWindow::BattleHeroActionWindow(const std::shared_ptr<BattleInterface> & owner)
	: CWindowObject(PLAYER_COLORED_BORDERED_STATUSBAR | SHADOW_DISABLED, ImagePath::builtin("newHorizonsOrdersWindowBackground.png"))
	, battle(owner)
{
	OBJECT_CONSTRUCTION;
	const int middle = pos.w / 2;
	decoration.push_back(std::make_shared<CLabel>(middle, 32, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, text("title")));
	state = std::make_shared<CLabel>(middle, 55, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, "");

	decoration.push_back(std::make_shared<CLabel>(orderTilesLeft + 4, 75, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, text("stancesCaption")));
	for(size_t i = 0; i < shownStances.size(); ++i)
		addTile(shownStances[i], Point(orderTilesLeft + orderTileStride * static_cast<int>(i), stanceTilesTop));
	decoration.push_back(std::make_shared<CLabel>(orderTilesLeft + 4, 231, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, text("ordersCaption")));
	for(size_t i = 0; i < shownOrders.size(); ++i)
		addTile(shownOrders[i], Point(orderTilesLeft + orderTileStride * static_cast<int>(i), orderTilesTop));

	const Rect box(orderTilesLeft, 390, 3 * orderTileStride + orderTileSize.x, 72);
	decoration.push_back(std::make_shared<BattleOrderPanel>(box, ""));
	inForce = std::make_shared<CMultiLineLabel>(Rect(box.x + 8, box.y + 3, box.w - 16, 34), FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "");
	cost = std::make_shared<CMultiLineLabel>(Rect(box.x + 8, box.y + 37, box.w - 16, 34), FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, text("cost"));

	decoration.push_back(std::make_shared<CLabel>(orderTilesLeft + 4, 481, FONT_SMALL, ETextAlignment::CENTERLEFT, Colors::YELLOW, text("footer")));
	cancel = std::make_shared<CButton>(Point(pos.w - orderTilesLeft - 64, 466), AnimationPath::builtin("ICANCEL"),
		CButton::tooltip(text("cancel"), text("cancel.help")), [this] { close(); }, EShortcut::GLOBAL_CANCEL);
	statusbar = CGStatusBar::create(std::make_shared<CPicture>(background->getSurface(),
		Rect(8, pos.h - ordersStatusBarHeight, pos.w - 16, 19), 8, pos.h - ordersStatusBarHeight));
	refresh();
}

void BattleHeroActionWindow::addTile(HeroCommand command, const Point & position)
{
	OBJECT_CONSTRUCTION;
	Tile tile;
	tile.command = command;
	tile.panel = std::make_shared<BattleOrderPanel>(Rect(position, orderTileSize), name(command));
	tile.button = std::make_shared<CButton>(position + Point((orderTileSize.x - orderIconSize) / 2, orderTitleBand + 4), icon(command),
		CButton::tooltip(), [this, command] { choose(command); });
	tile.button->setHoverable(true);
	// Two lines of the small font fit below the icon.
	tile.effect = std::make_shared<CMultiLineLabel>(Rect(position.x + 3, position.y + orderTitleBand + 72, orderTileSize.x - 6, 34),
		FONT_SMALL, ETextAlignment::TOPCENTER, Colors::WHITE, "");

	// The same text as a right-click, for players who look for a button. It chooses nothing.
	const std::weak_ptr<CButton> described = tile.button;
	auto details = std::make_shared<CButton>(position + Point(orderTileSize.x - 20, 3), AnimationPath::builtin("NH_info_button_small"),
		CButton::tooltip(text("details"), text("details.help")), [this, described]
		{
			const auto owner = currentBattle();
			const auto button = described.lock();
			if(owner && button)
				owner->curInt->showInfoDialog(button->getHelp());
		});
	details->setHoverable(true);
	decoration.push_back(std::move(details));
	tiles.push_back(std::move(tile));
}

std::shared_ptr<BattleInterface> BattleHeroActionWindow::currentBattle() const
{
	auto result = battle.lock();
	if(!result || CPlayerInterface::battleInt != result || !result->curInt)
		return {};
	return result;
}

void BattleHeroActionWindow::choose(HeroCommand command)
{
	// Availability may have changed since the window was last drawn; the authority checks the action again.
	const auto owner = currentBattle();
	if(!owner || !owner->makingTurn() || owner->curInt->isAutoFightOn || owner->isInTacticsMode()
		|| owner->actionsController->heroSpellcastingModeActive() || !owner->currentHero())
		refresh();
	else if(heroCommands::isStance(command))
		chooseStance(command);
	else
		chooseOrder(command);
}

void BattleHeroActionWindow::chooseStance(HeroCommand stance)
{
	const auto owner = currentBattle();
	const auto callback = owner->getBattle();
	const auto side = callback->battleGetMySide();
	if(callback->battleGetStance(side) == stance)
		return;
	if(!callback->battleCanUseHeroCommand(side, stance))
	{
		refresh();
		return;
	}
	const auto action = BattleAction::makeHeroCommand(side, stance);
	close();
	// Chosen Prayers first asks for its prayer and recipient.
	consecratedArmsPrayerUI::submitOrder(owner, action);
}

void BattleHeroActionWindow::chooseOrder(HeroCommand order)
{
	const auto owner = currentBattle();
	if(owner->actionsController->beginHeroOrderTargeting(order))
		close();
	else
		refresh();
}

void BattleHeroActionWindow::show(Canvas & canvas)
{
	refresh();
	CWindowObject::show(canvas);
}

void BattleHeroActionWindow::showAll(Canvas & canvas)
{
	refresh();
	CWindowObject::showAll(canvas);
}
