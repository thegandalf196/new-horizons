/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CCastleInterface.h"
#include "FortRecruitmentPresentation.h"
#include "TownBuildingPresentation.h"
#include "TownEstateUI.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/CComponent.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownDevelopment.h"
#include "../../lib/texts/MetaString.h"

namespace
{
std::string constructionLevelRequirement(const CGTownInstance & town, const CBuilding & building)
{
	const int required = newHorizonsTowns::requiredConstructionLevel(town, building);
	const int current = newHorizonsTowns::developmentLevel(town);
	if(required <= current)
		return {};

	auto text = MetaString::createFromTextID("new-horizons.town.level.requiredConstruction");
	text.replaceNumber(required);
	text.replaceNumber(current);
	return text.toString(&GAME->translator());
}
}

CHallInterface::CBuildingBox::CBuildingBox(int x, int y, const CGTownInstance * Town, const CBuilding * Building, bool dynamicFrame):
	town(Town),
	building(Building)
{
	OBJECT_CONSTRUCTION;
	addUsedEvents(LCLICK | SHOW_POPUP | HOVER);
	pos.x += x;
	pos.y += y;
	pos.w = 154;
	pos.h = 92;
	if(dynamicFrame)
		cardBackground = fortRecruitmentPresentation::createResponsiveFortCardBackground(pos.dimensions());

	state = GAME->interface()->cb->canBuildStructure(town, building->bid);
	if(state >= EBuildingState::BUILDING_ERROR)
		state = EBuildingState::FORBIDDEN;

	const auto visualState = state == EBuildingState::TOWN_LEVEL_REQUIRED ? EBuildingState::PREREQUIRES : state;
	const auto frame = static_cast<size_t>(visualState);
	constexpr std::array panelIndex =
	{
		3, 3, 3, 0, 0, 2, 2, 1, 2, 2
	};
	constexpr std::array iconIndex =
	{
		-1, -1, -1, 0, 0, 1, 2, -1, 1, 1
	};

	icon = std::make_shared<CAnimImage>(town->getTown()->clientInfo.buildingsIcons, building->bid.getNum(), 0, 2, 2);
	header = std::make_shared<CAnimImage>(AnimationPath::builtin("TPTHBAR"), panelIndex[frame], 0, 1, 73);
	if(iconIndex[frame] >=0)
		mark = std::make_shared<CAnimImage>(AnimationPath::builtin("TPTHCHK"), iconIndex[frame], 0, 136, 56);
	name = std::make_shared<CLabel>(78, 81, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE, building->getNameTranslated(), 150);

}

void CHallInterface::CBuildingBox::hover(bool on)
{
	if(on && state == EBuildingState::TOWN_LEVEL_REQUIRED)
	{
		ENGINE->statusbar()->write(constructionLevelRequirement(*town, *building));
		return;
	}
	if(on)
	{
		MetaString toPrint;
		if(state==EBuildingState::PREREQUIRES || state == EBuildingState::MISSING_BASE)
			toPrint.appendTextID("core.hallinfo.5");
		else if(state==EBuildingState::CANT_BUILD_TODAY)
			toPrint.appendTextID("core.genrltxt.223");
		else
			toPrint.appendTextID("core.hallinfo", static_cast<int>(state));
		toPrint.replaceTextID(building->getNameTextID());
		ENGINE->statusbar()->write(toPrint.toString(&GAME->translator()));
	}
	else
	{
		ENGINE->statusbar()->clear();
	}
}

void CHallInterface::CBuildingBox::clickPressed(const Point & cursorPosition)
{
	ENGINE->windows().createAndPushWindow<CBuildWindow>(town,building,state,0);
}

void CHallInterface::CBuildingBox::showPopupWindow(const Point & cursorPosition)
{
	ENGINE->windows().createAndPushWindow<CBuildWindow>(town,building,state,1);
}

CBuildWindow::CBuildWindow(const CGTownInstance *Town, const CBuilding * Building, EBuildingState state, bool rightClick):
	CWindowObject(PLAYER_COLORED | (rightClick ? RCLICK_POPUP : 0), ImagePath::builtin("TPUBUILD")),
	town(Town),
	building(Building)
{
	OBJECT_CONSTRUCTION;

	background->srcRect = Rect(0, 0, 395, 520); // fix white line under image (error in original resource) -> original height is 521 -> fixes #6492
	pos.h = 520;
	updateShadow();

	icon = std::make_shared<CAnimImage>(town->getTown()->clientInfo.buildingsIcons, building->bid.getNum(), 0, 125, 50);
	auto statusbarBackground = std::make_shared<CPicture>(background->getSurface(), Rect(8, pos.h - 26, pos.w - 16, 19), 8, pos.h - 26);
	statusbar = CGStatusBar::create(statusbarBackground);

	MetaString nameString;
	nameString.appendTextID("core.hallinfo.7");
	nameString.replaceTextID(building->getNameTextID());

	name = std::make_shared<CLabel>(197, 30, FONT_MEDIUM, ETextAlignment::CENTER, Colors::WHITE, nameString.toString(&GAME->translator()));
	description = std::make_shared<CTextBox>(townBuildingPresentation::description(*town, *building) + townEstateUI::constructionHelp(*town), Rect(33, 135, 329, 67), 0, FONT_MEDIUM, ETextAlignment::CENTER);
	stateText = std::make_shared<CTextBox>(getTextForState(state), Rect(33, 216, 329, 67), 0, FONT_SMALL, ETextAlignment::CENTER);

	const auto buildingCost = town->getBuildingCost(building->bid);

	//Create components for all required resources
	std::vector<std::shared_ptr<CComponent>> components;

	for(GameResID i : LIBRARY->resourceTypeHandler->getAllObjects())
	{
		if(buildingCost[i])
		{
			MetaString message;
			int resourceAmount = GAME->interface()->cb->getResourceAmount(i);
			bool canAfford = resourceAmount >= buildingCost[i];

			if(!canAfford && state != EBuildingState::ALREADY_PRESENT && settings["general"]["enableUiEnhancements"].Bool())
			{
				message.appendRawString("{H3Red|%d}/%d");
				message.replaceNumber(resourceAmount);
			}
			else
				message.appendRawString("%d");

			message.replaceNumber(buildingCost[i]);
			components.push_back(std::make_shared<CComponent>(ComponentType::RESOURCE, i, message.toString(&GAME->translator()), CComponent::small));
		}
	}

	cost = std::make_shared<CComponentBox>(components, Rect(25, 300, pos.w - 50, 130));

	if(!rightClick)
	{	//normal window

		MetaString tooltipYes;
		tooltipYes.appendTextID("core.genrltxt.595");
		tooltipYes.replaceTextID(building->getNameTextID());

		MetaString tooltipNo;
		tooltipNo.appendTextID("core.genrltxt.596");
		tooltipNo.replaceTextID(building->getNameTextID());

		buy = std::make_shared<CButton>(Point(45, 446), AnimationPath::builtin("IBUY30"), CButton::tooltip(tooltipYes.toString(&GAME->translator())), [&](){ buyFunc(); }, EShortcut::GLOBAL_ACCEPT);
		buy->setBorderColor(Colors::METALLIC_GOLD);
		buy->block(state != EBuildingState::ALLOWED || GAME->interface()->playerID != town->tempOwner || !GAME->interface()->makingTurn);

		cancel = std::make_shared<CButton>(Point(290, 445), AnimationPath::builtin("ICANCEL"), CButton::tooltip(tooltipNo.toString(&GAME->translator())), [&](){ close();}, EShortcut::GLOBAL_CANCEL);
		cancel->setBorderColor(Colors::METALLIC_GOLD);
	}
}

void CBuildWindow::buyFunc()
{
	GAME->interface()->cb->buildBuilding(town,building->bid);
	ENGINE->windows().popWindows(2); //we - build window and hall screen
}

std::string CBuildWindow::getTextForState(EBuildingState state)
{
	MetaString ret;
	if(state < EBuildingState::ALLOWED)
		ret.appendTextID("core.hallinfo", static_cast<int>(state));
	switch (state)
	{
	case EBuildingState::ALREADY_PRESENT:
	case EBuildingState::CANT_BUILD_TODAY:
	case EBuildingState::NO_RESOURCES:
		ret.replaceTextID(building->getNameTextID());
		break;
	case EBuildingState::ALLOWED:
		return GAME->translator().translate("core.genrltxt.219")
			+ (building->bid == BuildingID::CAPITOL ? "\n" + townEstateUI::capitolHelp(*town, false) : "");
	case EBuildingState::HAVE_CAPITAL:
		return townEstateUI::capitolHelp(*town, true);
	case EBuildingState::TOWN_LEVEL_REQUIRED:
		return constructionLevelRequirement(*town, *building);
	case EBuildingState::PREREQUIRES:
		{
			auto toStr = [&](const BuildingID build) -> std::string
			{
				return town->getTown()->buildings.at(build)->getNameTranslated();
			};

			ret.clear();
			ret.appendTextID("core.genrltxt.52");
			ret.appendEOL();
			ret.appendRawString(town->genBuildingRequirements(building->bid).toString(toStr));
			break;
		}
	case EBuildingState::MISSING_BASE:
		{
			ret.clear();
			ret.appendTextID("vcmi.townHall.missingBase");
			ret.replaceTextID(town->getTown()->buildings.at(building->upgrade)->getNameTextID());
			break;
		}
	}
	if(state == EBuildingState::PREREQUIRES || state == EBuildingState::MISSING_BASE)
	{
		const auto levelRequirement = constructionLevelRequirement(*town, *building);
		if(!levelRequirement.empty())
		{
			ret.appendEOL();
			ret.appendRawString(levelRequirement);
		}
	}
	return ret.toString(&GAME->translator());
}
