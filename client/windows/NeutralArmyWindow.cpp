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

#include "../../lib/entities/hero/FightingTroops.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/mapObjects/army/CCreatureSet.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace
{
constexpr int NEUTRAL_ARMY_WINDOW_WIDTH = 548;
constexpr int NEUTRAL_ARMY_WINDOW_HEIGHT = 322;
constexpr int BUTTON_ABOVE_BOTTOM = 59;
constexpr int THREAT_TOP = 270;
constexpr int THREAT_HEIGHT = 24;
constexpr int STACK_PITCH = 72;
constexpr Point PORTRAIT(58, 64);
constexpr int BUTTON_WIDTH = 100;

std::string neutralArmyText(const std::string & key)
{
	return LIBRARY->generaltexth->translate("vcmi.neutralArmyWindow." + key);
}

/// The threat as the map tooltip gives it, and only where that tooltip does. There it begins with an empty line.
std::string threatText(const CGHeroInstance & hero, const CGCreature & army)
{
	if(!settings["general"]["enableUiEnhancements"].Bool())
		return {};
	return boost::trim_copy(army.getThreatText(hero).toString(&GAME->translator()));
}
}

NeutralArmyWindow::NeutralArmyWindow(const CGHeroInstance & hero, const CGCreature & army, std::function<void(bool quickCombat)> onFight)
	: CWindowObject(0)
	, player(hero.getOwner())
	, onFight(std::move(onFight))
{
	pos.w = NEUTRAL_ARMY_WINDOW_WIDTH;
	const auto threat = threatText(hero, army);
	pos.h = NEUTRAL_ARMY_WINDOW_HEIGHT + (threat.empty() ? 0 : THREAT_HEIGHT);
	updateShadow();
	center();

	OBJECT_CONSTRUCTION;
	texture = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, pos.w, pos.h));

	const auto formation = army.getBattleFormation(&hero);
	const auto * creature = army.getCreature();
	// With several possible upgrades the fight itself decides which one it is.
	const auto * upgrade = creature->upgrades.size() == 1 ? creature->upgrades.begin()->toCreature() : creature;

	std::vector<Entry> enemies;
	for(size_t slot = 0; slot < formation.stacks.size(); ++slot)
		enemies.push_back({formation.upgradedStack == slot ? upgrade : creature, formation.stacks[slot]});

	const auto title = army.getExactQuantityText(&hero).toString(&GAME->translator());
	controls.push_back(std::make_shared<CLabel>(pos.w / 2, 30, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, title, pos.w - 40));
	addRow(50, enemies);

	controls.push_back(std::make_shared<CLabel>(pos.w / 2, 158, FONT_MEDIUM, ETextAlignment::CENTER, Colors::YELLOW, GAME->translator().translate(hero.getNameTextID())));
	std::vector<Entry> own;
	for(const auto & [slot, count] : newHorizonsHeroes::fightingTroops(hero))
		own.push_back({hero.getCreature(slot), count});
	addRow(172, own);

	if(!threat.empty())
		controls.push_back(std::make_shared<CLabel>(pos.w / 2, THREAT_TOP, FONT_MEDIUM, ETextAlignment::CENTER, Colors::WHITE, threat, pos.w - 40));

	const bool forced = settings["adventure"]["forceQuickCombat"].Bool();
	const bool quickByDefault = forced || settings["adventure"]["quickCombat"].Bool();
	const int gap = (pos.w - 3 * BUTTON_WIDTH) / 4;
	const auto attack = addButton(gap, neutralArmyText("attack.hover"), neutralArmyText("attack.help"), [this]() { fight(false); });
	const auto quick = addButton(2 * gap + BUTTON_WIDTH, LIBRARY->generaltexth->translate("core.genrltxt.574"), neutralArmyText("quickCombat.help"), [this]() { fight(true); });
	const auto retreat = addButton(3 * gap + 2 * BUTTON_WIDTH, neutralArmyText("retreat.hover"), neutralArmyText("retreat.help"), [this]() { close(); });
	if(forced)
	{
		attack->setTextOverlay(neutralArmyText("attack.hover"), FONT_SMALL, ColorRGBA(128, 128, 128));
		attack->block(true);
		// A blocked button takes no right click, so its explanation needs an area of its own.
		controls.push_back(std::make_shared<LRClickableAreaWText>(Rect(attack->pos.topLeft() - pos.topLeft(), attack->pos.dimensions()), "", neutralArmyText("attack.blocked")));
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
	auto button = std::make_shared<CButton>(Point(left, pos.h - BUTTON_ABOVE_BOTTOM), AnimationPath::builtin("settingsWindow/button100"), CButton::tooltip(label, help), action);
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
