/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownSpecialBuildingsUI.h"

#include "CCastleInterface.h"
#include "CWindowObject.h"
#include "InfoWindows.h"
#include "TownBuildingPresentation.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/CComponent.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "render/Canvas.h"
#include "render/Colors.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownBuildingInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace
{
constexpr std::array<BuildingID, 4> SPECIAL_SLOTS = {
	BuildingID::SPECIAL_1, BuildingID::SPECIAL_2, BuildingID::SPECIAL_3, BuildingID::SPECIAL_4
};

constexpr std::array<std::string_view, 19> CASTLE_GLYPH = {
	"          H  H  H          ",
	"          HHHHHHH          ",
	"          HGGGGGB          ",
	" H H H    HGGDGGH    H H H ",
	" HHHHH    HGGDGGH    HHHHH ",
	" HGGGB    HGGGGGB    HGGGB ",
	" HGDBB    HGGGGGB    HGDBB ",
	" HGGGBHHHHGGGGGGGHHHHHGGGB ",
	" HGGGBHGGHGGGGGGGHGGGHGGGB ",
	" HGGGBHGGHGGHHHGGHGGGHGGGB ",
	" HGGGBHGGHGHDDDHGHGGGHGGGB ",
	" HGGGBHGGHGD   DGHGGGHGGGB ",
	" HGDBBHGGHGD   DGHGGGHGDBB ",
	" HGGGBHGGHGD   DGHGGGHGGGB ",
	" HGGGBHGGHGD   DGHGGGHGGGB ",
	" HGGGBHGGHGD   DGHGGGHGGGB ",
	" HGGGBHGGHGD   DGHGGGHGGGB ",
	" HBBBBHBBHBD   DBHBBBHBBBB ",
	" BBBBBBBBBB     BBBBBBBBBB ",
};

ColorRGBA glyphColor(char pixel, bool dimmed)
{
	if(dimmed)
	{
		switch(pixel)
		{
		case 'H': return ColorRGBA(156, 144, 108, 220);
		case 'G': return ColorRGBA(130, 114, 76, 220);
		case 'B': return ColorRGBA(92, 76, 48, 220);
		default:  return ColorRGBA(24, 16, 10, 200);
		}
	}
	switch(pixel)
	{
	case 'H': return ColorRGBA(254, 243, 159, 255);
	case 'G': return ColorRGBA(226, 192, 98, 255);
	case 'B': return ColorRGBA(152, 112, 42, 255);
	default:  return ColorRGBA(28, 16, 8, 255);
	}
}

class CastleEmblemGlyph final : public CIntObject
{
	bool dimmed;

public:
	explicit CastleEmblemGlyph(bool dim) : dimmed(dim)
	{
		pos.w = static_cast<int>(CASTLE_GLYPH.front().size()) + 1;
		pos.h = static_cast<int>(CASTLE_GLYPH.size()) + 1;
	}

	void showAll(Canvas & to) override
	{
		const ColorRGBA shadow(18, 10, 4, dimmed ? 120 : 210);
		for(size_t y = 0; y < CASTLE_GLYPH.size(); ++y)
			for(size_t x = 0; x < CASTLE_GLYPH[y].size(); ++x)
			{
				const char p = CASTLE_GLYPH[y][x];
				if(p == 'H' || p == 'G' || p == 'B')
					to.drawColor(Rect(pos.x + static_cast<int>(x) + 1, pos.y + static_cast<int>(y) + 1, 1, 1), shadow);
			}
		for(size_t y = 0; y < CASTLE_GLYPH.size(); ++y)
			for(size_t x = 0; x < CASTLE_GLYPH[y].size(); ++x)
			{
				const char p = CASTLE_GLYPH[y][x];
				if(p != ' ')
					to.drawColor(Rect(pos.x + static_cast<int>(x), pos.y + static_cast<int>(y), 1, 1), glyphColor(p, dimmed));
			}
	}
};

bool isInteractiveSpecial(const CGTownInstance & town, BuildingID bid)
{
	const auto it = town.getTown()->buildings.find(bid);
	if(it == town.getTown()->buildings.end() || !it->second)
		return false;
	const CBuilding & b = *it->second;
	if(b.manualHeroVisit && town.rewardableBuildings.count(bid))
		return true;
	if(b.subId == BuildingSubID::CASTLE_GATE || b.subId == BuildingSubID::PORTAL_OF_SUMMONING
		|| b.subId == BuildingSubID::MYSTIC_POND || b.subId == BuildingSubID::BANK)
		return true;
	if(!b.marketModes.empty() || town.getWarMachineInBuilding(bid).hasValue())
		return true;
	const bool nhMagic = GAME && GAME->interface() && GAME->interface()->cb
		&& newHorizonsMagic::rulesActive(GAME->interface()->cb->getMagicRules());
	if(nhMagic && town.getFactionID() == FactionID::CONFLUX && bid == BuildingID::SPECIAL_3)
		return true;
	if(nhMagic && town.getFactionID() == FactionID::TOWER && bid == BuildingID::SPECIAL_2)
		return true;
	return std::any_of(b.buildingBonuses.begin(), b.buildingBonuses.end(),
		[](const auto & bonus) { return bonus && bonus->type == BonusType::THIEVES_GUILD_ACCESS; });
}

void activateBuildingInTown(ObjectInstanceID townId, BuildingID bid)
{
	if(GAME && GAME->interface() && GAME->interface()->castleInt
		&& GAME->interface()->castleInt->town && GAME->interface()->castleInt->town->id == townId
		&& GAME->interface()->castleInt->builds)
		GAME->interface()->castleInt->builds->buildingClicked(bid);
}

std::string buildingSubline(const CGTownInstance & town, BuildingID bid)
{
	const auto status = townBuildingPresentation::visitStatus(&town, bid);
	if(!status.empty())
		return status.toString(&GAME->translator());
	const auto it = town.getTown()->buildings.find(bid);
	std::string text = it != town.getTown()->buildings.end() && it->second
		? townBuildingPresentation::description(town, *it->second) : std::string();
	// Keep the row summary concise (first sentence); right-click shows the full text.
	if(const auto dot = text.find(". "); dot != std::string::npos && dot + 1 < text.size() && dot >= 24)
		text.resize(dot + 1);
	return text;
}

class SpecialBuildingRow final : public CIntObject
{
	std::shared_ptr<TransparentFilledRectangle> frame;
	std::shared_ptr<CAnimImage> icon;
	std::shared_ptr<CLabel> nameLabel;
	std::shared_ptr<CMultiLineLabel> statusBox;
	std::function<void()> onClick;
	std::string popupTitle;
	std::string popupBody;
	FactionID factionId;
	BuildingID buildingId;

public:
	SpecialBuildingRow(Point topLeft, int width, const CGTownInstance & town, BuildingID bid, std::function<void()> cb)
		: onClick(std::move(cb)), factionId(town.getFactionID()), buildingId(bid)
	{
		OBJECT_CONSTRUCTION;
		pos = Rect(pos.topLeft() + topLeft, Point(width, 66));
		addUsedEvents(LCLICK | SHOW_POPUP | HOVER);

		const auto & bld = *town.getTown()->buildings.at(bid);
		popupTitle = bld.getNameTranslated();
		popupBody = townBuildingPresentation::description(town, bld);
		if(const auto status = townBuildingPresentation::visitStatus(&town, bid); !status.empty())
			popupBody += "\n\n" + status.toString(&GAME->translator());

		frame = std::make_shared<TransparentFilledRectangle>(Rect(0, 0, width, 66),
			ColorRGBA(0, 0, 0, 72), Colors::METALLIC_GOLD);
		icon = std::make_shared<CAnimImage>(town.getTown()->clientInfo.buildingsIcons, bid.getNum(), Rect(6, 8, 108, 50));
		nameLabel = std::make_shared<CLabel>(122, 8, FONT_MEDIUM, ETextAlignment::TOPLEFT, Colors::YELLOW,
			bld.getNameTranslated(), width - 130);
		statusBox = std::make_shared<CMultiLineLabel>(Rect(122, 28, width - 130, 34), FONT_SMALL,
			ETextAlignment::TOPLEFT, Colors::WHITE, buildingSubline(town, bid));
	}

	void clickPressed(const Point & cursorPosition) override
	{
		if(onClick)
			onClick();
	}

	void showPopupWindow(const Point & cursorPosition) override
	{
		auto comp = std::make_shared<CComponent>(ComponentType::BUILDING, BuildingTypeUniqueID(factionId, buildingId));
		CRClickPopup::createAndPush(CInfoWindow::genText(popupTitle, popupBody), comp);
	}

	void hover(bool on) override
	{
		if(on)
			ENGINE->statusbar()->write(popupTitle);
		else
			ENGINE->statusbar()->clear();
	}
};

class TownSpecialBuildingPicker final : public CWindowObject
{
	std::shared_ptr<CFilledTexture> background;
	std::shared_ptr<CLabel> title;
	std::vector<std::shared_ptr<SpecialBuildingRow>> rows;
	std::shared_ptr<CButton> cancelButton;

public:
	TownSpecialBuildingPicker(const CGTownInstance & town, const std::vector<BuildingID> & buildings)
		: CWindowObject(PLAYER_COLORED | BORDERED)
	{
		OBJECT_CONSTRUCTION;
		constexpr int width = 456;
		constexpr int rowStep = 72;
		pos.w = width;
		pos.h = 44 + static_cast<int>(buildings.size()) * rowStep + 42;
		center();
		updateShadow();

		background = std::make_shared<CFilledTexture>(ImagePath::builtin("DiBoxBck"), Rect(0, 0, pos.w, pos.h));
		title = std::make_shared<CLabel>(width / 2, 18, FONT_MEDIUM, ETextAlignment::CENTER, Colors::YELLOW,
			"Special Buildings");

		const ObjectInstanceID townId = town.id;
		int y = 40;
		for(const BuildingID bid : buildings)
		{
			rows.push_back(std::make_shared<SpecialBuildingRow>(Point(14, y), width - 28, town, bid,
				[this, townId, bid]()
				{
					close();
					activateBuildingInTown(townId, bid);
				}));
			y += rowStep;
		}

		cancelButton = std::make_shared<CButton>(Point((width - 64) / 2, pos.h - 38),
			AnimationPath::builtin("ICANCEL.DEF"), CButton::tooltip(), [this]() { close(); },
			EShortcut::GLOBAL_CANCEL);
	}
};
}

namespace townSpecialBuildingsUI
{
std::vector<BuildingID> collectSpecialBuildings(const CGTownInstance & town)
{
	std::vector<BuildingID> interactive;
	std::vector<BuildingID> rewardable;
	for(const BuildingID bid : SPECIAL_SLOTS)
	{
		if(!town.hasBuilt(bid))
			continue;
		if(isInteractiveSpecial(town, bid))
			interactive.push_back(bid);
		else if(town.rewardableBuildings.count(bid))
			rewardable.push_back(bid);
	}
	interactive.insert(interactive.end(), rewardable.begin(), rewardable.end());
	return interactive;
}

void enterRewardable(const CGTownInstance & town, BuildingID building)
{
	const auto & bld = *town.getTown()->buildings.at(building);
	const auto comp = std::make_shared<CComponent>(ComponentType::BUILDING,
		BuildingTypeUniqueID(town.getFactionID(), building));
	const CGHeroInstance * hero = town.getVisitingHero();
	if(!hero)
	{
		if(town.getGarrisonHero())
		{
			GAME->interface()->showInfoDialog(
				"Move a hero to the visiting slot to use the " + bld.getNameTranslated() + ".", {comp});
			return;
		}
		MetaString message;
		message.appendTextID("core.genrltxt.273");
		message.replaceTextID(bld.getNameTextID());
		GAME->interface()->showInfoDialog(message.toString(&GAME->translator()), {comp});
		return;
	}

	const auto found = town.rewardableBuildings.find(building);
	if(found == town.rewardableBuildings.end() || !found->second)
		return;

	if(found->second->wasVisited(hero))
	{
		std::string text = townBuildingPresentation::description(town, bld);
		if(const auto status = townBuildingPresentation::visitStatus(&town, building); !status.empty())
			text += "\n\n" + status.toString(&GAME->translator());
		GAME->interface()->showInfoDialog(text, {comp});
		return;
	}

	if(town.getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
		return;

	std::string prompt = bld.getNameTranslated() + "\n\n" + townBuildingPresentation::description(town, bld);
	if(const auto status = townBuildingPresentation::visitStatus(&town, building); !status.empty())
		prompt += "\n\n" + status.toString(&GAME->translator());
	prompt += "\n\nGrant this benefit to " + GAME->translator().translate(hero->getNameTextID()) + "?";

	const ObjectInstanceID townId = town.id;
	GAME->interface()->showYesNoDialog(prompt,
		[townId, building]()
		{
			const auto * liveTown = GAME && GAME->interface() && GAME->interface()->cb
				? GAME->interface()->cb->getTown(townId) : nullptr;
			if(liveTown && liveTown->getVisitingHero()
				&& liveTown->getOwner() == GAME->interface()->playerID
				&& GAME->interface()->makingTurn)
				GAME->interface()->cb->visitTownBuilding(liveTown, building);
		}, nullptr, {comp});
}

std::shared_ptr<CButton> makeTownSpecialBuildingButton(Point position, const CGTownInstance & town)
{
	const auto buildings = collectSpecialBuildings(town);
	const bool hasAny = !buildings.empty();
	std::string hoverText = "Special Buildings";
	std::string helpText = "No special visiting buildings have been built in this town yet.";
	if(buildings.size() == 1)
	{
		const auto & bld = *town.getTown()->buildings.at(buildings.front());
		hoverText = bld.getNameTranslated();
		helpText = townBuildingPresentation::description(town, bld);
		if(const auto status = townBuildingPresentation::visitStatus(&town, buildings.front()); !status.empty())
			helpText += "\n\n" + status.toString(&GAME->translator());
	}
	else if(buildings.size() > 1)
	{
		helpText = "Choose a special building in this town:\n";
		for(const BuildingID bid : buildings)
			helpText += "\n• " + town.getTown()->buildings.at(bid)->getNameTranslated();
	}

	const ObjectInstanceID townId = town.id;
	auto result = std::make_shared<CButton>(position, AnimationPath::builtin("townRightButton48"),
		CButton::tooltip(hoverText, helpText),
		[townId]()
		{
			const auto * liveTown = GAME && GAME->interface() && GAME->interface()->cb
				? GAME->interface()->cb->getTown(townId) : nullptr;
			if(!liveTown)
				return;
			const auto current = collectSpecialBuildings(*liveTown);
			if(current.size() == 1)
				activateBuildingInTown(townId, current.front());
			else if(current.size() > 1)
				ENGINE->windows().createAndPushWindow<TownSpecialBuildingPicker>(*liveTown, current);
		});
	{
		OBJECT_CONSTRUCTION_TARGETED(result.get());
		result->setOverlay(std::make_shared<CastleEmblemGlyph>(!hasAny));
	}
	result->block(!hasAny || !GAME->interface()->playerID.isValidPlayer());
	return result;
}
}
