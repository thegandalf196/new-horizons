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

namespace HeroCommandUI
{
std::string name(HeroCommand command);
}

/// Recessed leather panel of the Orders window, drawn with the hero window's bevel
/// colours over the dialog leather. A titled panel is the tile of one stance or Order: its
/// name band and frame show whether it is ready, in force or unavailable.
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

/// The hero's action besides spells: the four stances in the first row, the four Orders in the second.
class BattleHeroActionWindow final : public CWindowObject
{
	struct Tile
	{
		HeroCommand command;
		std::shared_ptr<BattleOrderPanel> panel;
		std::shared_ptr<CButton> button;
		std::shared_ptr<CMultiLineLabel> effect;
	};

	std::weak_ptr<BattleInterface> battle;
	std::vector<Tile> tiles;
	std::vector<std::shared_ptr<CIntObject>> decoration;
	std::shared_ptr<CLabel> state;
	std::shared_ptr<CMultiLineLabel> inForce;
	std::shared_ptr<CMultiLineLabel> cost;
	std::shared_ptr<CButton> cancel;
	std::shared_ptr<CGStatusBar> statusbar;

	std::shared_ptr<BattleInterface> currentBattle() const;
	void addTile(HeroCommand command, const Point & position);
	void refresh();
	void refreshTile(Tile & tile, BattleInterface & owner, const std::string & commonReason);
	void choose(HeroCommand command);
	void chooseStance(HeroCommand stance);
	void chooseOrder(HeroCommand order);

public:
	explicit BattleHeroActionWindow(const std::shared_ptr<BattleInterface> & battle);
	void show(Canvas & canvas) override;
	void showAll(Canvas & canvas) override;
};
