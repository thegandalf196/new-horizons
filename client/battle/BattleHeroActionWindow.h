/*
 * BattleHeroActionWindow.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../windows/CWindowObject.h"
#include "../../lib/battle/HeroCommand.h"

class BattleInterface;
class CButton;
class CGStatusBar;
class CLabel;
class CMultiLineLabel;
class CGHeroInstance;
class JsonNode;

namespace HeroCommandUI
{
std::string name(HeroCommand command);
}

/// Recessed leather panel of the Orders window, drawn with the hero window's bevel
/// colours over the dialog leather. A titled panel is one Order's card: its name
/// band and frame show whether the Order is ready, active or unavailable.
class BattleOrderPanel final : public CIntObject
{
public:
	enum class State { READY, ACTIVE, UNAVAILABLE };

	BattleOrderPanel(const Rect & area, const std::string & title);
	void setState(State next);
	State getState() const { return state; }
	void showAll(Canvas & to) override;

private:
	State state = State::READY;
	std::shared_ptr<CLabel> titleLabel;
};

/// One authoritative hero action: an existing spell or an Order.
class BattleHeroActionWindow final : public CWindowObject
{
	std::weak_ptr<BattleInterface> battle;
	const bool ordersOnly;
	std::vector<std::pair<HeroCommand, std::shared_ptr<CButton>>> commands;
	std::shared_ptr<CButton> spellButton;
	std::shared_ptr<CMultiLineLabel> targetReadback;
	std::shared_ptr<CButton> cancel;
	std::shared_ptr<CMultiLineLabel> orderInstructions;
	std::shared_ptr<CLabel> state;
	std::vector<std::shared_ptr<CIntObject>> labels;
	std::vector<std::shared_ptr<CMultiLineLabel>> effectLabels;
	std::vector<std::shared_ptr<BattleOrderPanel>> orderCards; // parallel to commands (Orders layout only)
	std::shared_ptr<CGStatusBar> statusbar;

	std::shared_ptr<BattleInterface> currentBattle() const;
	void refresh();
	bool refreshCommandButtons(const std::shared_ptr<BattleInterface> & owner, const CGHeroInstance * hero);
	void createOrdersLayout();
	void addOrderDetailsButton(HeroCommand command, Point position, const std::shared_ptr<CButton> & order,
		const std::shared_ptr<CMultiLineLabel> & effect);
	void cancelSelection();
	void refreshEffects(const CGHeroInstance & hero, const JsonNode & rules, int divineMandateEfficiencyBonusPercent);
	void setStateText(const std::string & text);
	void chooseCommand(HeroCommand command);
	void chooseSpell();
	void chooseTargetedCommand(HeroCommand command);

public:
	explicit BattleHeroActionWindow(const std::shared_ptr<BattleInterface> & battle, bool ordersOnlyMode = false);
	void show(Canvas & canvas) override;
	void showAll(Canvas & canvas) override;
};
