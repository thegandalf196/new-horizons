/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ElementalNexusWindow.h"

#include "CCastleInterface.h"
#include "CWindowObject.h"
#include "InfoWindows.h"
#include "../CPlayerInterface.h"
#include "../ClientNetPackVisitors.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../render/Colors.h"
#include "../widgets/TextControls.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/ElementalNexus.h"
#include "../../lib/networkPacks/ElementalNexusPacks.h"
#include "../../lib/texts/MetaString.h"
#include "../../lib/CConfigHandler.h"

namespace
{
using newHorizonsElementalNexus::Mode;

std::string nexusText(const std::string & id)
{
	return GAME->translator().translate(id);
}

std::string modeName(Mode mode)
{
	return nexusText(newHorizonsElementalNexus::modeNameTextId(mode));
}

std::string modeEffect(Mode mode)
{
	if(mode == Mode::RAINBOW)
		return nexusText("new-horizons.conflux.nexus.effect.rainbow");
	auto effect = MetaString::createFromTextID("new-horizons.conflux.nexus.effect.focused");
	effect.replaceRawString(modeName(mode));
	return effect.toString(&GAME->translator());
}

ImagePath modeIcon(Mode mode)
{
	static constexpr std::array<const char *, newHorizonsElementalNexus::MODE_COUNT> icons = {
		"NH_conflux/nexus/icons/rainbow.png", "NH_conflux/nexus/icons/air.png", "NH_conflux/nexus/icons/water.png",
		"NH_conflux/nexus/icons/fire.png", "NH_conflux/nexus/icons/earth.png"};
	return ImagePath::builtin(icons.at(static_cast<size_t>(mode)));
}

/// One framed hall icon with its mode name; a click selects it.
class NexusModeTile final : public CIntObject
{
	Mode mode;
	bool selectable;
	std::function<void(Mode)> onSelect;
	std::shared_ptr<CPicture> icon;
	std::shared_ptr<TransparentFilledRectangle> frame;
	std::shared_ptr<TransparentFilledRectangle> highlight;
	std::shared_ptr<CLabel> name;

public:
	static constexpr int WIDTH = 154;
	static constexpr int HEIGHT = 94;

	NexusModeTile(Point position, Mode mode, bool current, bool selectable, std::function<void(Mode)> onSelect)
		: CIntObject(LCLICK | SHOW_POPUP, position), mode(mode), selectable(selectable), onSelect(std::move(onSelect))
	{
		OBJECT_CONSTRUCTION;
		pos.w = WIDTH;
		pos.h = HEIGHT;
		icon = std::make_shared<CPicture>(modeIcon(mode), Point(2, 2));
		frame = std::make_shared<TransparentFilledRectangle>(Rect(0, 0, WIDTH, 74), ColorRGBA(0, 0, 0, 0), Colors::METALLIC_GOLD, 2);
		highlight = std::make_shared<TransparentFilledRectangle>(Rect(0, 0, WIDTH, 74), ColorRGBA(0, 0, 0, 0), Colors::YELLOW, 2);
		const auto title = current ? modeName(mode) + " " + nexusText("new-horizons.conflux.nexus.current") : modeName(mode);
		name = std::make_shared<CLabel>(WIDTH / 2, 84, FONT_SMALL, ETextAlignment::CENTER,
			current ? Colors::YELLOW : Colors::WHITE, title);
	}

	void setSelected(bool selected)
	{
		highlight->setEnabled(selected);
		frame->setEnabled(!selected);
	}

	void clickPressed(const Point & cursorPosition) override
	{
		if(selectable)
			onSelect(mode);
	}

	void showPopupWindow(const Point & cursorPosition) override
	{
		CRClickPopup::createAndPush(modeName(mode) + "\n\n" + modeEffect(mode));
	}
};

class ElementalNexusWindow final : public CWindowObject
{
	static constexpr int WIDTH = 522;
	static constexpr int HEIGHT = 356;

	ObjectInstanceID townId;
	Mode selected;
	std::shared_ptr<CFilledTexture> texture;
	std::shared_ptr<CLabel> heading;
	std::shared_ptr<CTextBox> description;
	std::vector<std::shared_ptr<NexusModeTile>> tiles;
	std::shared_ptr<CTextBox> status;
	std::shared_ptr<CButton> confirmButton;
	std::shared_ptr<CButton> cancelButton;

	void select(Mode mode)
	{
		selected = mode;
		for(size_t index = 0; index < tiles.size(); ++index)
			tiles[index]->setSelected(newHorizonsElementalNexus::allModes[index] == mode);
		redraw();
	}

	void confirm()
	{
		const auto * town = GAME->interface()->cb->getTown(townId);
		if(town && town->elementalNexus.mode != selected)
			GAME->interface()->cb->changeElementalNexusMode(townId, selected);
		close();
	}

	static std::string statusText(const CGTownInstance & town, bool canChange)
	{
		auto line = MetaString::createFromTextID("new-horizons.conflux.nexus.status.current");
		line.replaceRawString(modeName(town.elementalNexus.mode));
		auto result = line.toString(&GAME->translator());
		if(!canChange && town.getOwner() == GAME->interface()->playerID
			&& newHorizonsElementalNexus::changedThisWeek(town, newHorizonsElementalNexus::currentWeek(*GAME->interface()->cb)))
			result += " " + nexusText("new-horizons.conflux.nexus.status.changed");
		else if(canChange)
			result += " " + nexusText("new-horizons.conflux.nexus.status.nextWeek");
		return result;
	}

public:
	ElementalNexusWindow(const CGTownInstance & town, bool canChange)
		: CWindowObject(BORDERED), townId(town.id), selected(town.elementalNexus.mode)
	{
		OBJECT_CONSTRUCTION;
		pos.w = WIDTH;
		pos.h = HEIGHT;
		center();
		texture = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, pos.w, pos.h));
		heading = std::make_shared<CLabel>(WIDTH / 2, 22, FONT_MEDIUM, ETextAlignment::CENTER, Colors::YELLOW,
			town.getTown()->buildings.at(BuildingID::SPECIAL_3)->getNameTranslated());
		description = std::make_shared<CTextBox>(nexusText("new-horizons.conflux.nexus.choose"), Rect(24, 38, WIDTH - 48, 34), 0,
			FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);

		// Three icons on the first row and two centred beneath, on the hall icons' native 150x70 scale
		constexpr int gap = 12;
		const std::array<Point, newHorizonsElementalNexus::MODE_COUNT> positions = {
			Point(24, 78), Point(24 + NexusModeTile::WIDTH + gap, 78), Point(24 + 2 * (NexusModeTile::WIDTH + gap), 78),
			Point((WIDTH - 2 * NexusModeTile::WIDTH - gap) / 2, 178),
			Point((WIDTH - 2 * NexusModeTile::WIDTH - gap) / 2 + NexusModeTile::WIDTH + gap, 178)};
		for(size_t index = 0; index < positions.size(); ++index)
		{
			const auto mode = newHorizonsElementalNexus::allModes[index];
			tiles.push_back(std::make_shared<NexusModeTile>(positions[index], mode, mode == town.elementalNexus.mode,
				canChange, [this](Mode chosen) { select(chosen); }));
		}
		status = std::make_shared<CTextBox>(statusText(town, canChange), Rect(24, 274, WIDTH - 48, 38), 0,
			FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
		confirmButton = std::make_shared<CButton>(Point(WIDTH / 2 - 84, 312), AnimationPath::builtin("IOKAY.DEF"),
			CButton::tooltip(), [this] { confirm(); }, EShortcut::GLOBAL_ACCEPT);
		cancelButton = std::make_shared<CButton>(Point(WIDTH / 2 + 20, 312), AnimationPath::builtin("ICANCEL.DEF"),
			CButton::tooltip(), [this] { close(); }, EShortcut::GLOBAL_CANCEL);
		select(selected);
		updateShadow();
	}
};
}

namespace elementalNexusUI
{
bool tryOpen(const CGTownInstance & town, BuildingID building)
{
	if(building != BuildingID::SPECIAL_3 || !newHorizonsElementalNexus::isBuilt(town))
		return false;
	const auto * player = GAME->interface();
	const auto week = newHorizonsElementalNexus::currentWeek(*player->cb);
	// Other modes are only offered when the server would accept a change; viewing is always possible
	bool canChange = player->makingTurn && town.getOwner() == player->playerID
		&& !newHorizonsElementalNexus::changedThisWeek(town, week);
	ENGINE->windows().createAndPushWindow<ElementalNexusWindow>(town, canChange);
	return true;
}
}

void ApplyClientNetPackVisitor::visitSetElementalNexusMode(SetElementalNexusMode & pack)
{
	if(settings["session"]["headless"].Bool())
		return;
	// removeBuilding recreates every town structure, so the Nexus shows its new mode's frames
	for(const auto & window : ENGINE->windows().findWindows<CCastleInterface>())
		if(window->town->id == pack.town)
			window->removeBuilding(BuildingID::SPECIAL_3);
}
