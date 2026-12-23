/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "CWindowObject.h"

#include "../../lib/constants/EntityIdentifiers.h"

class CButton;
class CCreature;
class CFilledTexture;
class CGCreature;
class CGHeroInstance;

/// Shows a neutral army beside the hero's own before they fight, and lets the
/// player attack, use quick combat or retreat. Closing the window is a retreat.
class NeutralArmyWindow final : public CWindowObject
{
	PlayerColor player;
	std::function<void(bool quickCombat)> onFight;
	std::shared_ptr<CFilledTexture> texture;
	std::vector<std::shared_ptr<CIntObject>> controls;

	/// One centred row of portraits with exact counts.
	struct Entry
	{
		const CCreature * creature;
		int count;
	};
	void addRow(int top, const std::vector<Entry> & entries);
	std::shared_ptr<CButton> addButton(int left, const std::string & label, const std::string & help, const std::function<void()> & action);
	void fight(bool quickCombat);

public:
	NeutralArmyWindow(const CGHeroInstance & hero, const CGCreature & army, std::function<void(bool quickCombat)> onFight);
	void showAll(Canvas & to) override;
};
