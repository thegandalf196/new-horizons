/*
 * OpeningStanceControl.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../gui/CIntObject.h"
#include "../../lib/battle/HeroCommand.h"

class CAnimImage;
class CGHeroInstance;

/// Four small pictures in the hero window: the stance in which this hero begins every battle.
class OpeningStanceControl final : public CIntObject
{
	class Cell final : public CIntObject
	{
		OpeningStanceControl & owner;
		const HeroCommand stance;
		std::shared_ptr<CAnimImage> picture;
		std::string hoverText;

	public:
		Cell(OpeningStanceControl & owner, HeroCommand stance, const Point & position);
		void refresh();
		void clickPressed(const Point & cursorPosition) override;
		void showPopupWindow(const Point & cursorPosition) override;
		void hover(bool on) override;
		void showAll(Canvas & to) override;
	};

	const CGHeroInstance * hero = nullptr;
	HeroCommand chosen = HeroCommand::NONE; ///< as drawn
	std::vector<std::shared_ptr<Cell>> cells;

public:
	explicit OpeningStanceControl(const Point & position);
	/// Hides the control when the rules of this hero have no stances.
	void setHero(const CGHeroInstance * newHero);
	void show(Canvas & to) override;
};
