/*
 * BattleHeroActionWindow.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "BattleHeroActionWindow.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/Unit.h"
#include "BattleInterface.h"
#include "BattleWindow.h"
#include "BattleActionsController.h"
#include "ConsecratedArmsPrayerFlow.h"
#include "NewHorizonsBattleStatus.h"
#include "NewHorizonsOrderPresentation.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../gui/WindowHandler.h"
#include "../gui/Shortcut.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../windows/InfoWindows.h"
#include "render/Canvas.h"
#include "../render/Colors.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

#include <algorithm>

using namespace newHorizonsOrderPresentation;

std::string HeroCommandUI::name(HeroCommand command)
{
	switch(command)
	{
		case HeroCommand::CHARGE: return "Charge";
		case HeroCommand::HOLD_THE_LINE: return "Hold the Line";
		case HeroCommand::FOCUS_FIRE: return "Focus Fire";
		case HeroCommand::RIPOSTE: return "Riposte";
		case HeroCommand::BRACE: return "Brace";
		case HeroCommand::PROTECT: return "Protect";
		case HeroCommand::FLANK: return "Flank";
		case HeroCommand::SECOND_WIND: return "Second Wind";
		case HeroCommand::FEINT: return "Feint";
		case HeroCommand::VANGUARD: return "Vanguard";
		default: return "None";
	}
}

namespace
{
// Bevel colours shared with the generated New Horizons hero window panels.
const ColorRGBA panelShade(45, 31, 20);
const ColorRGBA panelLight(174, 139, 82);
const ColorRGBA panelInner(99, 72, 43);
const ColorRGBA unavailableTitle(150, 140, 120);

constexpr int orderCardWidth = 148;
constexpr int orderCardHeight = 132;
constexpr int orderCardStride = 156;
constexpr int orderCardsLeft = 22;
constexpr int orderCardsTop = 94;
constexpr int orderTitleBand = 20;

/// Generated dialog background sized for two or three rows of Order cards.
ImagePath ordersBackground(const std::shared_ptr<BattleInterface> & owner)
{
	const JsonNode * rules = owner ? &owner->getBattle()->getBattle()->getHeroCommandRules() : nullptr;
	const int rows = static_cast<int>((visibleCommandDisplays(rules).size() + 3) / 4);
	return ImagePath::builtin("newHorizonsOrdersWindowBackground" + std::to_string(std::clamp(rows, 2, 3)) + ".png");
}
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
		titleLabel->setColor(state == State::UNAVAILABLE ? unavailableTitle : Colors::YELLOW);
	// The frame sits beneath the Order's icon and texts, so repaint the whole window.
	redraw();
}

void BattleOrderPanel::showAll(Canvas & to)
{
	const Rect r = pos;
	// Recess: darkened leather inside a shade-over-light bevel, like the hero window's panels.
	to.drawColorBlended(Rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), ColorRGBA(0, 0, 0, state == State::UNAVAILABLE ? 150 : 96));
	if(titleLabel)
	{
		to.drawColorBlended(Rect(r.x + 2, r.y + 2, r.w - 4, orderTitleBand - 2), ColorRGBA(0, 0, 0, 72));
		to.drawLine(Point(r.x + 2, r.y + orderTitleBand), Point(r.x + r.w - 3, r.y + orderTitleBand), panelInner, panelInner);
	}
	to.drawLine(Point(r.x, r.y), Point(r.x + r.w - 1, r.y), panelShade, panelShade);
	to.drawLine(Point(r.x, r.y), Point(r.x, r.y + r.h - 1), panelShade, panelShade);
	to.drawLine(Point(r.x, r.y + r.h - 1), Point(r.x + r.w - 1, r.y + r.h - 1), panelLight, panelLight);
	to.drawLine(Point(r.x + r.w - 1, r.y), Point(r.x + r.w - 1, r.y + r.h - 1), panelLight, panelLight);
	to.drawBorder(Rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), state == State::ACTIVE ? Colors::METALLIC_GOLD : panelInner);
	if(state == State::ACTIVE)
		to.drawBorder(Rect(r.x + 2, r.y + 2, r.w - 4, r.h - 4), Colors::YELLOW);
	CIntObject::showAll(to);
}

BattleHeroActionWindow::BattleHeroActionWindow(const std::shared_ptr<BattleInterface> & owner, bool ordersOnlyMode)
	: CWindowObject(ordersOnlyMode ? (PLAYER_COLORED_BORDERED_STATUSBAR | SHADOW_DISABLED) : 0,
		ordersOnlyMode ? ordersBackground(owner) : ImagePath::builtin("NH_hero_actions_back")), battle(owner), ordersOnly(ordersOnlyMode)
{
	OBJECT_CONSTRUCTION;
	if(ordersOnly)
	{
		createOrdersLayout();
		refresh();
		return;
	}
	labels.push_back(std::make_shared<CLabel>(320, 29, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, "Hero action"));
	labels.push_back(std::make_shared<CLabel>(320, 57, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, "Orders use the shared Hero Action; no Mana or Command is spent."));
	state = std::make_shared<CLabel>(320, 80, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, "");

	// The battle's own Cast Spell button (48x36), centred where the larger custom button stood.
	spellButton = std::make_shared<CButton>(Point(44, 124), AnimationPath::builtin("icm005"),
		CButton::tooltip("Spells", "Open the existing spellbook. Casting shares the hero's action with Orders."),
		[this] { chooseSpell(); });
	labels.push_back(std::make_shared<CLabel>(120, 115, FONT_MEDIUM, ETextAlignment::TOPLEFT, Colors::WHITE, "Spells"));
	labels.push_back(std::make_shared<CMultiLineLabel>(Rect(120, 143, 470, 38), FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::WHITE, "Your learned magic. Normal spellbook, mana and targeting requirements still apply."));

	const auto battleOwner = currentBattle();
	const auto visible = visibleCommandDisplays(battleOwner ? &battleOwner->getBattle()->getBattle()->getHeroCommandRules() : nullptr);
	for(size_t i = 0; i < visible.size(); ++i)
	{
		const auto & display = visible[i];
		const auto command = display.command;
		const Point position(30 + static_cast<int>(i % 4) * 150, 216 + static_cast<int>(i / 4) * 90);
		auto button = std::make_shared<CButton>(position, AnimationPath::builtin(display.image),
			CButton::tooltip(display.name, display.description), [this, command]
			{
				if(isTargeted(command))
					chooseTargetedCommand(command);
				else
					chooseCommand(command);
			});
		button->setHoverable(true);
		commands.emplace_back(command, button);
		labels.push_back(std::make_shared<CLabel>(position.x + 32, position.y - 14, FONT_MEDIUM, ETextAlignment::CENTER, Colors::WHITE, display.name));
		effectLabels.push_back(std::make_shared<CMultiLineLabel>(Rect(position.x - 34, position.y + 66, 140, 34), FONT_SMALL, ETextAlignment::TOPLEFT,
			Colors::WHITE, ""));
		addOrderDetailsButton(command, position + Point(74, 22), button, effectLabels.back());
	}
	labels.push_back(std::make_shared<CMultiLineLabel>(Rect(28, 463, 472, 41), FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE,
		"Commands affect current troops only; no war machines.\nLater summons and clones do not inherit effects."));
	cancel = std::make_shared<CButton>(Point(pos.w - 72, pos.h - 38), AnimationPath::builtin("ICANCEL"),
		CButton::tooltip("Cancel", "Return to battle without spending an action."), [this] { cancelSelection(); }, EShortcut::GLOBAL_CANCEL);
	refresh();
}

void BattleHeroActionWindow::createOrdersLayout()
{
	// Stock dialog chrome: DIALGBOX frame and status bar come with the background;
	// each Order sits in its own recessed card and keeps the native 64px four-state button.
	labels.push_back(std::make_shared<CLabel>(pos.w / 2, 34, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, "Orders"));
	labels.push_back(std::make_shared<CLabel>(pos.w / 2, 60, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, "Orders use the shared Hero Action; no Mana or Command is spent."));
	state = std::make_shared<CLabel>(pos.w / 2, 80, FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, "");
	const auto battleOwner = currentBattle();
	const auto visible = visibleCommandDisplays(battleOwner ? &battleOwner->getBattle()->getBattle()->getHeroCommandRules() : nullptr);
	for(size_t i = 0; i < visible.size(); ++i)
	{
		const auto & display = visible[i];
		const auto command = display.command;
		const int left = orderCardsLeft + orderCardStride * static_cast<int>(i % 4);
		const int top = orderCardsTop + (orderCardHeight + 8) * static_cast<int>(i / 4);
		orderCards.push_back(std::make_shared<BattleOrderPanel>(Rect(left, top, orderCardWidth, orderCardHeight), display.name));
		const Point icon(left + (orderCardWidth - 64) / 2, top + orderTitleBand + 4);
		auto button = std::make_shared<CButton>(icon, AnimationPath::builtin(display.image),
			CButton::tooltip(display.name, display.description), [this, command]
			{
				if(isTargeted(command))
					chooseTargetedCommand(command);
				else
					chooseCommand(command);
			});
		button->setHoverable(true);
		commands.emplace_back(command, button);
		// Two lines of the small font fit below the icon without touching the card's bevel.
		effectLabels.push_back(std::make_shared<CMultiLineLabel>(Rect(left + 4, top + orderTitleBand + 72, orderCardWidth - 8, 34), FONT_SMALL,
			ETextAlignment::TOPCENTER, Colors::WHITE, ""));
		addOrderDetailsButton(command, Point(left + orderCardWidth - 20, top + 3), button, effectLabels.back());
	}
	const int cardsBottom = orderCardsTop + (orderCardHeight + 8) * static_cast<int>((visible.size() + 3) / 4) - 8;
	const Rect notes(orderCardsLeft, cardsBottom + 8, 4 * orderCardStride - 8, 80);
	labels.push_back(std::make_shared<BattleOrderPanel>(notes, ""));
	targetReadback = std::make_shared<CMultiLineLabel>(Rect(notes.x + 8, notes.y + 5, notes.w - 16, 34), FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "");
	labels.push_back(targetReadback);
	orderInstructions = std::make_shared<CMultiLineLabel>(Rect(notes.x + 8, notes.y + 41, notes.w - 16, 34), FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE,
		"Targeted Orders select stacks directly on the battlefield.\nRight-click/Escape cancels without spending an action.");
	const auto footer = battleOwner && heroCommands::isRevisedRules(
		battleOwner->getBattle()->getBattle()->getHeroCommandRules())
		? "Most Orders end this round; Vanguard uses the displayed duration."
		: "Orders end with this round.";
	// Cancelling the choice uses the original framed cancel button, above the status bar.
	cancel = std::make_shared<CButton>(Point(pos.w - orderCardsLeft - 64, pos.h - 26 - 8 - 30), AnimationPath::builtin("ICANCEL"),
		CButton::tooltip("Cancel", "Return to battle without spending an action."), [this] { cancelSelection(); }, EShortcut::GLOBAL_CANCEL);
	labels.push_back(std::make_shared<CLabel>(orderCardsLeft + 4, pos.h - 26 - 8 - 15, FONT_SMALL, ETextAlignment::CENTERLEFT, Colors::YELLOW, footer));
	statusbar = CGStatusBar::create(std::make_shared<CPicture>(background->getSurface(), Rect(8, pos.h - 26, pos.w - 16, 19), 8, pos.h - 26));
}

void BattleHeroActionWindow::cancelSelection()
{
	close(); // Inspecting or cancelling an ordinary Order never spends resources.
}

std::shared_ptr<BattleInterface> BattleHeroActionWindow::currentBattle() const
{
	auto result = battle.lock();
	if(!result || CPlayerInterface::battleInt != result || !result->curInt)
		return {};
	return result;
}

void BattleHeroActionWindow::setStateText(const std::string & text)
{
	// CLabel::setText schedules a parent redraw even when its text is unchanged.
	// refresh runs during show, so do not perpetually dirty the whole chooser.
	if(state->getText() != text)
		state->setText(text);
}

void BattleHeroActionWindow::refreshEffects(const CGHeroInstance & hero, const JsonNode & rules,
	int divineMandateEfficiencyBonusPercent)
{
	// Command and standing perks also affect these values. Re-read the shared
	// calculation on refresh; only changed labels request a redraw.
	for(size_t i = 0; i < commands.size(); ++i)
	{
		if(commands[i].first == HeroCommand::FEINT || commands[i].first == HeroCommand::VANGUARD)
			continue; // Refreshed from live preparation below, outside the legacy rating cache.
		// The snapshot's coefficient helper is the single source of truth for
		// the preview. The client only formats the returned numbers.
		const auto effects = commandEffects(rules, commands[i].first, hero,
			divineMandateEfficiencyBonusPercent);
		if(i < effectLabels.size() && effectLabels[i]->getText() != effects)
			effectLabels[i]->setText(effects);
	}
}

void BattleHeroActionWindow::chooseTargetedCommand(HeroCommand command)
{
	auto owner = currentBattle();
	if(!owner || !ordersOnly)
	{
		refresh();
		return;
	}
	if(!owner->makingTurn() || owner->curInt->isAutoFightOn || owner->isInTacticsMode()
		|| owner->actionsController->heroSpellcastingModeActive() || !owner->currentHero())
	{
		refresh();
		return;
	}
	const auto callback = owner->getBattle();
	const auto side = callback->battleGetMySide();
	if(!callback->battleCanBeginHeroCommand(side, command))
	{
		if(command == HeroCommand::PROTECT)
			owner->curInt->showInfoDialog("Protect unavailable. No legal Protector/Ward pair is available; the two friendly unit footprints must touch.");
		else
			owner->curInt->showInfoDialog(HeroCommandUI::name(command) + " unavailable. No legal target is available right now.");
		refresh();
		return;
	}
	if(!owner->actionsController->beginHeroOrderTargeting(command))
	{
		owner->curInt->showInfoDialog(HeroCommandUI::name(command) + " unavailable. Reopen Orders and try again.");
		refresh();
		return;
	}
	close();
}

void BattleHeroActionWindow::chooseCommand(HeroCommand command)
{
	auto owner = currentBattle();
	if(!owner)
	{
		close();
		return;
	}
	auto callback = owner->getBattle();
	const auto side = callback->battleGetMySide();
	if(!owner->makingTurn() || owner->curInt->isAutoFightOn || owner->isInTacticsMode() || owner->actionsController->heroSpellcastingModeActive() ||
		!callback->battleCanUseHeroCommand(side, command))
	{
		refresh();
		return;
	}
	const auto action = BattleAction::makeHeroCommand(side, command);
	// Never set the shared action budget or bonuses in the frontend.
	// The original hero-action request path validates again on the authority;
	// Chosen Prayers first asks for its prayer and recipient.
	close();
	consecratedArmsPrayerUI::submitOrder(owner, action);
}

void BattleHeroActionWindow::chooseSpell()
{
	if(ordersOnly)
		return;
	auto owner = currentBattle();
	if(!owner)
	{
		close();
		return;
	}
	// Button availability may have changed since the chooser was last drawn.
	// Preserve the chooser on refusal, just as chooseCommand does.
	auto callback = owner->getBattle();
	const auto * hero = owner->currentHero();
	const auto spellProblem = hero ? callback->battleCanCastSpell(hero, spells::Mode::HERO) : ESpellCastProblem::INVALID;
	if(!owner->makingTurn() || owner->curInt->isAutoFightOn || owner->isInTacticsMode() || owner->actionsController->heroSpellcastingModeActive() ||
		!hero || (spellProblem != ESpellCastProblem::OK && spellProblem != ESpellCastProblem::CASTS_PER_TURN_LIMIT))
	{
		refresh();
		return;
	}
	close();
	owner->windowObject->openSpellbook();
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
