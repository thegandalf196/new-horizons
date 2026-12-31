/*
 * UnitActionPanel.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../gui/CIntObject.h"
#include "../../lib/battle/PossiblePlayerBattleAction.h"
#include "../../lib/filesystem/ResourcePath.h"

class CFilledTexture;
class TransparentFilledRectangle;
class CToggleButton;
class CLabel;
class BattleInterface;

class UnitActionPanel : public CIntObject
{
private:
	std::shared_ptr<CFilledTexture> background;
	std::shared_ptr<TransparentFilledRectangle> rect;
	std::vector<std::shared_ptr<CToggleButton>> buttons;
	/// The enchanted attack and shot, only for a creature that can make one.
	std::shared_ptr<CToggleButton> enchantedAttackButton;
	std::shared_ptr<CToggleButton> enchantedShotButton;

	BattleInterface & owner;

	void testAndAddAction(const std::vector<PossiblePlayerBattleAction> & allActions, const std::vector<PossiblePlayerBattleAction::Actions> & actionFilter, const ImagePath & iconPath, const std::string & descriptionTextID );
	void testAndAddSpell(const std::vector<PossiblePlayerBattleAction> & allActions, const SpellID & spellFilter );

	void addEnchantedAction(const std::vector<PossiblePlayerBattleAction> & allActions, const std::vector<PossiblePlayerBattleAction::Actions> & actionFilter,
		const ImagePath & iconPath, const ImagePath & plainIconPath, const std::string & descriptionTextID, std::shared_ptr<CToggleButton> & button);
	/// Marks the button of the enchantment that attacks of the active stack carry now.
	void markChosenEnchantment();

	void restoreAllActions();
	void setActions(int buttonIndex, const std::vector<PossiblePlayerBattleAction> & newActions);
public:
	static constexpr int ACTION_SLOTS = 12;

	UnitActionPanel(BattleInterface & owner);

	void setPossibleActions(const std::vector<PossiblePlayerBattleAction> & actions);
	void clearSelection();

	std::vector<std::tuple<SpellID, bool>> getSpells() const;

	void show(Canvas & to) override;
};
