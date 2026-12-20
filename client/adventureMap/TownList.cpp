/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CList.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../PlayerLocalState.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Images.h"
#include "../widgets/ObjectLists.h"
#include "../widgets/RadialMenu.h"
#include "../windows/CCastleInterface.h"
#include "../windows/InfoWindows.h"
#include "render/Canvas.h"
#include "render/Colors.h"
#include "render/EFont.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/TownDevelopment.h"
#include "../../lib/texts/MetaString.h"

namespace
{
bool hasIdleProjectOffice(const CGTownInstance & town)
{
	return newHorizonsGovernors::projectsEnabled(*town.cb) && town.cb->getGovernorProject(town.id).empty();
}
}

std::shared_ptr<CIntObject> CTownList::createItem(size_t index)
{
	if (GAME->interface()->localState->getOwnedTowns().size() > index)
		return std::make_shared<CTownItem>(this, GAME->interface()->localState->getOwnedTown(index));
	return std::make_shared<CAnimImage>(AnimationPath::builtin("ITPA"), 0);
}

CTownList::CTownItem::CTownItem(CTownList *parent, const CGTownInstance *Town):
	CListItem(parent),
	town(Town)
{
	OBJECT_CONSTRUCTION;
	picture = std::make_shared<CAnimImage>(AnimationPath::builtin("ITPA"), 0);
	pos = picture->pos;
	update();

	addUsedEvents(GESTURE | KEYBOARD);
}

std::shared_ptr<CIntObject> CTownList::CTownItem::genSelection()
{
	return std::make_shared<CAnimImage>(AnimationPath::builtin("ITPA"), 1);
}

void CTownList::CTownItem::update()
{
	size_t iconIndex = town->getTown()->clientInfo.icons[town->hasFort()][town->built >= newHorizonsGovernors::dailyBuildingOrderCap(*town)];

	picture->setFrame(iconIndex + 2);
	redraw();
}

void CTownList::CTownItem::showAll(Canvas & to)
{
	CListItem::showAll(to);
	if(!town->cb->areGovernorsEnabled())
		return;
	const auto numeral = std::to_string(newHorizonsTowns::developmentLevel(*town));
	const Point corner = picture->pos.bottomRight() - Point(2, 2);
	to.drawText(corner + Point(1, 1), FONT_TINY, Colors::BLACK, ETextAlignment::BOTTOMRIGHT, numeral);
	to.drawText(corner, FONT_TINY, Colors::YELLOW, ETextAlignment::BOTTOMRIGHT, numeral);
	if(hasIdleProjectOffice(*town))
	{
		const Point marker = picture->pos.topLeft() + Point(2, 1);
		to.drawText(marker + Point(1, 1), FONT_SMALL, Colors::BLACK, ETextAlignment::TOPLEFT, "!");
		to.drawText(marker, FONT_SMALL, Colors::YELLOW, ETextAlignment::TOPLEFT, "!");
	}
}

void CTownList::CTownItem::select(bool on)
{
	if(on)
		GAME->interface()->localState->setSelection(town);
}

void CTownList::CTownItem::forceSelect()
{
	GAME->interface()->localState->setSelection(town, true);
}

void CTownList::CTownItem::open()
{
	GAME->interface()->openTownWindow(town);
}

void CTownList::CTownItem::showTooltip()
{
	CRClickPopup::createAndPush(town, pos.center());
}

void CTownList::CTownItem::gesture(bool on, const Point & initialPosition, const Point & finalPosition)
{
	if(!on)
		return;

	const std::vector<const CGTownInstance *> towns = GAME->interface()->localState->getOwnedTowns();
	size_t townIndex = vstd::find_pos(towns, town);

	if(townIndex + 1 > towns.size() || !towns.at(townIndex))
		return;

	if(towns.size() < 2)
		return;

	int townUpperPos = (townIndex < 1) ? -1 : townIndex - 1;
	int townLowerPos = (townIndex > towns.size() - 2) ? -1 : townIndex + 1;

	auto updateList = [](){
		for (auto ci : ENGINE->windows().findWindows<CCastleInterface>())
		{
			ci->townlist->updateWidget();
			ci->townlist->select(ci->town);
		}
	};

	std::vector<RadialMenuConfig> menuElements = {
		{ RadialMenuConfig::ITEM_ALT_NN, townUpperPos > -1, "altUpTop", "vcmi.radialWheel.moveTop", [updateList, townIndex]()
		{
			for (int i = townIndex; i > 0; i--)
				GAME->interface()->localState->swapOwnedTowns(i, i - 1);
			updateList();
		} },
		{ RadialMenuConfig::ITEM_ALT_NW, townUpperPos > -1, "altUp", "vcmi.radialWheel.moveUp", [updateList, townIndex, townUpperPos](){GAME->interface()->localState->swapOwnedTowns(townIndex, townUpperPos); updateList(); } },
		{ RadialMenuConfig::ITEM_ALT_SW, townLowerPos > -1, "altDown", "vcmi.radialWheel.moveDown", [updateList, townIndex, townLowerPos](){ GAME->interface()->localState->swapOwnedTowns(townIndex, townLowerPos); updateList(); } },
		{ RadialMenuConfig::ITEM_ALT_SS, townLowerPos > -1, "altDownBottom", "vcmi.radialWheel.moveBottom", [updateList, townIndex, towns]()
		{
			for (int i = townIndex; i < towns.size() - 1; i++)
				GAME->interface()->localState->swapOwnedTowns(i, i + 1);
			updateList();
		} },
	};

	ENGINE->windows().createAndPushWindow<RadialMenu>(pos.center(), menuElements, true);
}

void CTownList::CTownItem::keyPressed(EShortcut key)
{
	if(parent->selected != this->shared_from_this())
		return;

	const std::vector<const CGTownInstance *> towns = GAME->interface()->localState->getOwnedTowns();
	size_t townIndex = vstd::find_pos(towns, town);

	if(townIndex + 1 > towns.size() || !towns.at(townIndex))
		return;

	if(towns.size() < 2)
		return;

	int townUpperPos = (townIndex < 1) ? -1 : townIndex - 1;
	int townLowerPos = (townIndex > towns.size() - 2) ? -1 : townIndex + 1;

	switch(key)
	{
	case EShortcut::LIST_TOWN_UP:
		if(townUpperPos > -1)
			GAME->interface()->localState->swapOwnedTowns(townIndex, townUpperPos);
		break;

	case EShortcut::LIST_TOWN_DOWN:
		if(townLowerPos > -1)
			GAME->interface()->localState->swapOwnedTowns(townIndex, townLowerPos);
		break;

	case EShortcut::LIST_TOWN_TOP:
		if(townUpperPos > -1)
			for (int i = townIndex; i > 0; i--)
				GAME->interface()->localState->swapOwnedTowns(i, i - 1);
		break;

	case EShortcut::LIST_TOWN_BOTTOM:
		if(townLowerPos > -1)
			for (int i = townIndex; i < towns.size() - 1; i++)
				GAME->interface()->localState->swapOwnedTowns(i, i + 1);
		break;
	}

	for (auto ki : ENGINE->windows().findWindows<CCastleInterface>())
		ki->townChange(); //update list
}

std::string CTownList::CTownItem::getHoverText()
{
	auto name = town->getObjectName().toString(&GAME->translator());
	if(hasIdleProjectOffice(*town))
		name += " - " + GAME->translator().translate("new-horizons.governors.project.idle");
	return name;
}

CTownList::CTownList(int visibleItemsCount, Rect widgetPosition, Point firstItemOffset, Point itemOffsetDelta, size_t initialItemsCount)
	: CList(visibleItemsCount, widgetPosition)
{
	createList(firstItemOffset, itemOffsetDelta, initialItemsCount);
}

void CTownList::select(const CGTownInstance * town)
{
	selectIndex(vstd::find_pos(GAME->interface()->localState->getOwnedTowns(), town));
}

void CTownList::updateElement(const CGTownInstance * town)
{
	updateWidget();
}

void CTownList::updateWidget()
{
	auto & towns = GAME->interface()->localState->getOwnedTowns();

	listBox->resize(towns.size());

	for (size_t i = 0; i < towns.size(); ++i)
	{
		auto item = std::dynamic_pointer_cast<CTownItem>(listBox->getItem(i));

		if (!item)
			continue;

		if (item->town == towns[i])
		{
			item->update();
		}
		else
		{
			listBox->reset();
			break;
		}
	}

	if (GAME->interface()->localState->getCurrentTown())
		select(GAME->interface()->localState->getCurrentTown());

	CList::update();
}

void CTownList::refreshSelected()
{
	if(getSelectedIndex() != -1)
		dynamic_cast<CTownItem*>(this->listBox->getItem(getSelectedIndex()).get())->forceSelect();
}
