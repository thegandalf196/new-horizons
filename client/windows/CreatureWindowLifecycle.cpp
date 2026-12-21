/*
 * CreatureWindowLifecycle.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CCreatureWindow.h"
#include "CStackExperienceDetailsWindow.h"

#include "../CPlayerInterface.h"
#include "render/Canvas.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../widgets/ObjectLists.h"
#include "../gui/WindowHandler.h"
#include "../GameEngine.h"
#include "../GameInstance.h"

#include "../../lib/CStack.h"
#include "../../lib/ConditionalWait.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/entities/artifact/ArtifactUtils.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/gameState/UpgradeInfo.h"
#include "../../lib/networkPacks/ArtifactLocation.h"
#include "../../lib/texts/CGeneralTextHandler.h"

#include "CreatureUnitView.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"

CCommanderSkillIcon::CCommanderSkillIcon(std::shared_ptr<CIntObject> object_, bool isMasterAbility_, std::function<void()> callback)
	: object(),
	  isMasterAbility(isMasterAbility_),
	  isSelected(false),
	  callback(callback)
{
	pos = object_->pos;
	this->isMasterAbility = isMasterAbility_;
	setObject(object_);
}

void CCommanderSkillIcon::setObject(std::shared_ptr<CIntObject> newObject)
{
	if(object)
		removeChild(object.get());
	object = newObject;
	addChild(object.get());
	object->moveTo(pos.topLeft());
	redraw();
}

void CCommanderSkillIcon::clickPressed(const Point & cursorPosition)
{
	callback();
	select();
}

void CCommanderSkillIcon::select()
{
	isSelected = true;
	redraw();
}

void CCommanderSkillIcon::deselect()
{
	isSelected = false;
	redraw();
}

bool CCommanderSkillIcon::getIsMasterAbility()
{
	return isMasterAbility;
}

void CCommanderSkillIcon::show(Canvas &to)
{
	CIntObject::show(to);

	if(isMasterAbility && isSelected)
		to.drawBorder(pos, Colors::YELLOW, 2);
}

CStackWindow::CWindowSection::CWindowSection(CStackWindow * parent, const ImagePath & backgroundPath, int yOffset)
	: parent(parent)
{
	pos.y += yOffset;
	OBJECT_CONSTRUCTION;
	if(!backgroundPath.empty())
	{
		background = std::make_shared<CPicture>(backgroundPath);
		pos.w = background->pos.w;
		pos.h = background->pos.h;
	}
}



CStackWindow::CStackWindow(const CStack * stack, bool popup)
	: CWindowObject(BORDERED | (popup ? RCLICK_POPUP : 0)),
	info(std::make_unique<UnitView>())
{
	info->stack = stack;
	info->stackNode = stack->base;
	info->commander = dynamic_cast<const CCommanderInstance*>(stack->base);
	info->creature = stack->unitType();
	info->creatureCount = stack->getCount();
	info->popupWindow = popup;
	if(const auto * battle = stack->getBattle())
		info->owner = battle->battleGetOwnerHero(stack);
	info->machineName = newHorizonsEquipment::deployedMachineName(info->owner, *stack);
	init();
}

CStackWindow::CStackWindow(const CStackInstance * stack, bool popup)
	: CWindowObject(BORDERED | (popup ? RCLICK_POPUP : 0)),
	info(std::make_unique<UnitView>())
{
	info->stackNode = stack;
	info->creature = stack->getCreature();
	info->creatureCount = stack->getCount();
	info->popupWindow = popup;
	info->owner = dynamic_cast<const CGHeroInstance *> (stack->getArmy());
	init();
}

CStackWindow::CStackWindow(const CStackInstance * stack, std::function<void()> dismiss, const UpgradeInfo & upgradeInfo, std::function<void(CreatureID)> callback)
	: CWindowObject(BORDERED),
	info(std::make_unique<UnitView>())
{
	info->stackNode = stack;
	info->creature = stack->getCreature();
	info->creatureCount = stack->getCount();

	if(upgradeInfo.canUpgrade())
	{
		info->upgradeInfo = std::make_optional(UnitView::StackUpgradeInfo(upgradeInfo));
		info->upgradeInfo->callback = callback;
	}

	info->dismissInfo = std::make_optional(UnitView::StackDismissInfo());
	info->dismissInfo->callback = dismiss;
	info->owner = dynamic_cast<const CGHeroInstance *> (stack->getArmy());
	init();
}

CStackWindow::CStackWindow(const CCommanderInstance * commander, bool popup)
	: CWindowObject(BORDERED | (popup ? RCLICK_POPUP : 0)),
	info(std::make_unique<UnitView>())
{
	info->stackNode = commander;
	info->creature = commander->getCreature();
	info->commander = commander;
	info->creatureCount = 1;
	info->popupWindow = popup;
	info->owner = dynamic_cast<const CGHeroInstance *> (commander->getArmy());
	init();
}

CStackWindow::CStackWindow(const CCommanderInstance * commander, std::vector<ui32> &skills, std::function<void(ui32)> callback)
	: CWindowObject(BORDERED),
	info(std::make_unique<UnitView>())
{
	initCommanderLevelUpData(commander, skills, callback);
	init();
}

CStackWindow::~CStackWindow() = default;

void CStackWindow::initCommanderLevelUpData(const CCommanderInstance * commander, const std::vector<ui32> & skills, const std::function<void(ui32)> & callback)
{
	GAME->interface()->showingDialog->setBusy();
	selectionSubmitted = false;

	info->stackNode = commander;
	info->creature = commander->getCreature();
	info->commander = commander;
	info->creatureCount = 1;
	info->levelupInfo = std::make_optional(UnitView::CommanderLevelInfo());
	info->levelupInfo->skills = skills;
	info->levelupInfo->callback = callback;
	info->owner = dynamic_cast<const CGHeroInstance *> (commander->getArmy());
}

void CStackWindow::updateCommanderLevelUpData(const CCommanderInstance * commander, std::vector<ui32> & skills, const std::function<void(ui32)> & callback)
{
	OBJECT_CONSTRUCTION;

	initCommanderLevelUpData(commander, skills, callback);

	if(!background)
	{
		init();
		return;
	}

	resolveCategory();
	fakeNode.reset();
	activeBonuses.clear();

	switchButtons.clear();
	mainSection.reset();
	activeSpellsSection.reset();
	commanderMainSection.reset();
	commanderBonusesSection.reset();
	bonusesSection.reset();
	buttonsSection.reset();
	commanderTab.reset();

	selectedIcon = nullptr;
	selectedSkill = skills.empty() ? -1 : skills.front();
	activeTab = 0;

	pos = Rect();
	initBonusesList();
	initSections();
	background->pos = pos;

	setRedrawParent(true);
	redraw();
}

bool CStackWindow::isCommanderLevelUpDialog() const
{
	return info && info->commander && info->levelupInfo.has_value();
}

void CStackWindow::submitSelection()
{
	if(!selectionSubmitted)
	{
		if(info->levelupInfo)
		{
			if(info->levelupInfo->skills.empty())
				info->levelupInfo->callback(0);
			else
				info->levelupInfo->callback(vstd::find_pos(info->levelupInfo->skills, selectedSkill));
		}

		selectionSubmitted = true;
		GAME->interface()->showingDialog->setFree();
	}

	if(closeOnSelection)
		close();
}

void CStackWindow::close()
{
	if(!selectionSubmitted && info->levelupInfo && !info->levelupInfo->skills.empty())
		return;

	CWindowObject::close();
}

void CStackWindow::showStackExperienceDetailsWindow()
{
	// Requires a real stack and an active interface/callback for preview calculations.
	if(!info->stackNode || !GAME->interface())
		return;

	auto detailsWindow = std::make_shared<StackExperienceDetailsWindow>(info->stackNode, info->creature);
	ENGINE->windows().pushWindow(std::static_pointer_cast<IShowActivatable>(detailsWindow));
}

std::string CStackWindow::getCommanderSkillDescription(int skillIndex, int skillLevel)
{
	constexpr std::array skillNames = {
		"attack",
		"defence",
		"health",
		"damage",
		"speed",
		"magic"
	};

	std::string textID = TextIdentifier("vcmi", "commander", "skill", skillNames.at(skillIndex), skillLevel).get();

	return LIBRARY->generaltexth->translate(textID);
}


std::shared_ptr<CIntObject> CStackWindow::switchTab(size_t index)
{
	std::shared_ptr<CIntObject> ret;
	switch(index)
	{
	case 0:
		{
			activeTab = 0;
			ret = commanderMainSection;
		}
		break;
	case 1:
		{
			activeTab = 1;
			ret = commanderBonusesSection;
		}
		break;
	default:
		break;
	}

	return ret;
}

void CStackWindow::removeStackArtifact(ArtifactPosition pos)
{
	auto art = info->stackNode->getArt(ArtifactPosition::CREATURE_SLOT);
	if(!art)
	{
		logGlobal->error("Attempt to remove missing artifact");
		return;
	}
	const auto slot = ArtifactUtils::getArtBackpackPosition(info->owner, art->getTypeId());
	if(slot != ArtifactPosition::PRE_FIRST)
	{
		auto artLoc = ArtifactLocation(info->owner->id, pos);
		artLoc.creature = info->stackNode->getArmy()->findStack(info->stackNode);
		GAME->interface()->cb->swapArtifacts(artLoc, ArtifactLocation(info->owner->id, slot));
		stackArtifactButton.reset();
		stackArtifact.reset();
		redraw();
	}
}
void CStackWindow::setCloseOnSelection(bool value)
{
	closeOnSelection = value;
}
