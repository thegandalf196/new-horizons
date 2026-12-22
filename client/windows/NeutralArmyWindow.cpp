/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NeutralArmyWindow.h"

#include "CMessage.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/mapObjects/army/CCreatureSet.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"

#include <boost/algorithm/string/replace.hpp>

#include <numeric>

namespace
{
constexpr int WINDOW_WIDTH = 548;
constexpr int WINDOW_HEIGHT = 322;
constexpr int STACK_PITCH = 72;
constexpr Point PORTRAIT(58, 64);
constexpr int BUTTON_WIDTH = 100;

std::string text(const std::string & key)
{
	return LIBRARY->generaltexth->translate("vcmi.neutralArmyWindow." + key);
}

std::string troopText(const std::string & key, int count, const CCreature & type)
{
	std::string result = text(key);
	boost::replace_first(result, "%d", std::to_string(count));
	boost::replace_first(result, "%s", count == 1 ? type.getNameSingularTranslated() : type.getNamePluralTranslated());
	return result;
}
}

NeutralArmyWindow::NeutralArmyWindow(const CGHeroInstance & hero, const CGCreature & army, std::function<void(bool quickCombat)> onFight)
	: CWindowObject(0)
	, player(hero.getOwner())
	, onFight(std::move(onFight))
{
	pos.w = WINDOW_WIDTH;
	pos.h = WINDOW_HEIGHT;
	updateShadow();
	center();

	OBJECT_CONSTRUCTION;
	texture = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, pos.w, pos.h));

	const auto formation = army.getBattleFormation(&hero);
	const auto * creature = army.getCreature();
	const auto * upgrade = creature;
	int upgradedCount = 0;
	if(formation.upgradedStack)
	{
		upgradedCount = formation.stacks[*formation.upgradedStack];
		// With several possible upgrades the fight itself decides which one it is.
		if(creature->upgrades.size() == 1)
			upgrade = creature->upgrades.begin()->toCreature();
	}

	std::vector<Entry> enemies;
	for(size_t slot = 0; slot < formation.stacks.size(); ++slot)
		enemies.push_back({formation.upgradedStack == slot ? upgrade : creature, formation.stacks[slot]});

	const int total = std::accumulate(formation.stacks.begin(), formation.stacks.end(), 0);
	std::string title = troopText("troop", total - upgradedCount, *creature);
	if(upgradedCount > 0)
		title += ", " + troopText(upgrade == creature ? "troopUpgraded" : "troop", upgradedCount, *upgrade);
	controls.push_back(std::make_shared<CLabel>(pos.w / 2, 30, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, title, pos.w - 40));
	addRow(50, enemies);

	controls.push_back(std::make_shared<CLabel>(pos.w / 2, 158, FONT_MEDIUM, ETextAlignment::CENTER, Colors::YELLOW, GAME->translator().translate(hero.getNameTextID())));
	std::vector<Entry> own;
	for(const auto & [slot, stack] : hero.Slots())
		own.push_back({stack->getCreature(), stack->getCount()});
	addRow(172, own);

	const bool forced = settings["adventure"]["forceQuickCombat"].Bool();
	const bool quickByDefault = forced || settings["adventure"]["quickCombat"].Bool();
	const int gap = (pos.w - 3 * BUTTON_WIDTH) / 4;
	const auto attack = addButton(gap, text("attack.hover"), text("attack.help"), [this]() { fight(false); });
	const auto quick = addButton(2 * gap + BUTTON_WIDTH, LIBRARY->generaltexth->translate("core.genrltxt.574"), text("quickCombat.help"), [this]() { fight(true); });
	const auto retreat = addButton(3 * gap + 2 * BUTTON_WIDTH, text("retreat.hover"), text("retreat.help"), [this]() { close(); });
	if(forced)
	{
		attack->setTextOverlay(text("attack.hover"), FONT_SMALL, ColorRGBA(128, 128, 128));
		attack->block(true);
		// A blocked button takes no right click, so its explanation needs an area of its own.
		controls.push_back(std::make_shared<LRClickableAreaWText>(Rect(attack->pos.topLeft() - pos.topLeft(), attack->pos.dimensions()), "", text("attack.blocked")));
	}
	retreat->assignedKey = EShortcut::GLOBAL_CANCEL;

	const auto & standard = quickByDefault ? quick : attack;
	standard->assignedKey = EShortcut::GLOBAL_ACCEPT;
	standard->setBorderColor(Colors::METALLIC_GOLD);
}

void NeutralArmyWindow::addRow(int top, const std::vector<Entry> & entries)
{
	int left = (pos.w - static_cast<int>(entries.size()) * STACK_PITCH) / 2;
	for(const auto & entry : entries)
	{
		const Point at(left + (STACK_PITCH - PORTRAIT.x) / 2, top);
		const int middle = left + STACK_PITCH / 2;
		controls.push_back(std::make_shared<TransparentFilledRectangle>(Rect(at - Point(1, 1), PORTRAIT + Point(2, 2)),
			ColorRGBA(0, 0, 0, 115), Colors::METALLIC_GOLD));
		controls.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("TWCRPORT"), entry.creature->getIconIndex(), 0, at.x, at.y));
		controls.push_back(std::make_shared<CLabel>(middle, top + PORTRAIT.y + 11, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, std::to_string(entry.count)));
		left += STACK_PITCH;
	}
}

std::shared_ptr<CButton> NeutralArmyWindow::addButton(int left, const std::string & label, const std::string & help, const std::function<void()> & action)
{
	auto button = std::make_shared<CButton>(Point(left, 263), AnimationPath::builtin("settingsWindow/button100"), CButton::tooltip(label, help), action);
	button->setTextOverlay(label, FONT_SMALL, Colors::YELLOW);
	button->setHoverable(true);
	controls.push_back(button);
	return button;
}

void NeutralArmyWindow::fight(bool quickCombat)
{
	const auto agreed = onFight; // closing may destroy this window
	close();
	agreed(quickCombat);
}

void NeutralArmyWindow::showAll(Canvas & to)
{
	CWindowObject::showAll(to);
	CMessage::drawBorder(player, to, pos.w, pos.h, pos.x, pos.y);
}
