/*
 * CGarrisonInt.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CGarrisonInt.h"

#include "Buttons.h"
#include "Images.h"
#include "TextControls.h"
#include "RadialMenu.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../UIHelper.h"
#include "../gui/WindowHandler.h"
#include "render/IImage.h"
#include "../windows/CCreatureWindow.h"
#include "../windows/CWindowWithArtifacts.h"
#include "../windows/GUIClasses.h"
#include "../windows/CommandPresentation.h"
#include "CommandArmySlotPresentation.h"
#include "MarchLeftIndicator.h"
#include "MarchLeftWarning.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../CPlayerInterface.h"

#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/TextOperations.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/ArtifactUtils.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/networkPacks/ArtifactLocation.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/gameState/UpgradeInfo.h"

namespace
{
bool mineDefenderSlot(const CArmedInstance * army, SlotID slot)
{
	const auto * mine = dynamic_cast<const CGMine *>(army);
	return mine && mine->isCompanySlot(slot);
}
}

bool CGarrisonSlot::mineDefenderLocked() const
{
	return mineDefenderSlot(getObj(), ID);
}

bool CGarrisonInt::checkCommandSwap(const CArmedInstance * leftArmy, const CArmedInstance * rightArmy,
	SlotID leftSlot, SlotID rightSlot) const
{
	if(mineDefenderSlot(leftArmy, leftSlot) || mineDefenderSlot(rightArmy, rightSlot))
		return false;
	const auto * leftCreature = leftArmy ? leftArmy->getCreature(leftSlot) : nullptr;
	const auto * rightCreature = rightArmy ? rightArmy->getCreature(rightSlot) : nullptr;
	return (!leftCreature || UIHelper::checkArmySlot(rightArmy, rightSlot, leftCreature->getId()))
		&& (!rightCreature || UIHelper::checkArmySlot(leftArmy, leftSlot, rightCreature->getId()));
}

void CGarrisonSlot::setHighlight(bool on)
{
	if (on)
		selectionImage->enable(); //show
	else
		selectionImage->disable(); //hide
}

void CGarrisonSlot::hover (bool on)
{
	////Hoverable::hover(on);
	if(on)
	{
		if(mineDefenderLocked())
		{
			ENGINE->statusbar()->write("Mercenary Company: these Rogues defend this mine and cannot be moved or dismissed.");
			return;
		}
		if(commandLocked())
		{
			MetaString text = MetaString::createFromTextID("new-horizons.command.slot.lockedStatus");
			text.replaceTokenRawString("%SLOT%", commandPresentation::slotName(ID));
			ENGINE->statusbar()->write(text.toString(&GAME->translator()));
			return;
		}
		MetaString temp;
		if(creature)
		{
			if(owner->getSelection())
			{
				if(owner->getSelection() == this)
				{
					temp.appendTextID("core.tcommand.4"); //View %s
					temp.replaceNameSingular(creature->getId());
				}
				else if (owner->getSelection()->creature == creature)
				{
					temp.appendTextID("core.tcommand.2"); //Combine %s armies
					temp.replaceNameSingular(creature->getId());
				}
				else if (owner->getSelection()->creature)
				{
					temp.appendTextID("core.tcommand.7"); //Exchange %s with %s
					temp.replaceNameSingular(owner->getSelection()->creature->getId());
					temp.replaceNameSingular(creature->getId());
				}
				else
				{
					logGlobal->warn("Warning - shouldn't be - highlighted void slot %d", owner->getSelection()->ID.getNum());
					logGlobal->warn("Highlighted set to nullptr");
					owner->selectSlot(nullptr);
				}
			}
			else
			{
				const bool isHeroOnMap = owner->upperArmy() // Hero is not a visitor and not a garrison defender
					&& owner->upperArmy()->ID == Obj::HERO
					&& (!owner->lowerArmy() || owner->lowerArmy()->ID == Obj::HERO) // one hero or we are in the Heroes exchange window
					&& !(static_cast<const CGHeroInstance*>(owner->upperArmy()))->isGarrisoned();

				if(owner->showMoveUnitsOnHover && owner->isStackTransferLocked(this))
					temp.appendTextID("vcmi.garrison.cannotMoveUnit");
				else if(owner->showMoveUnitsOnHover)
					temp.appendTextID("core.tcommand.6"); //Move %s
				else if(isHeroOnMap)
					temp.appendTextID("core.genrltxt.481"); //Select %s
				else if(upg == EGarrisonType::UPPER)
					temp.appendTextID("core.tcommand.12"); //Select %s (in garrison)
				else // Hero is visiting some object (town, mine, etc)
					temp.appendTextID("core.tcommand.32"); //Select %s (visiting)

				temp.replaceNameSingular(creature->getId());
			}
		}
		else
		{
			if(owner->getSelection())
			{
				const CArmedInstance *highl = owner->getSelection()->getObj();
				if(  highl->needsLastStack()		//we are moving stack from hero's
				  && highl->stacksCount() == 1	//it's only stack
				  && owner->getSelection()->upg != upg	//we're moving it to the other garrison
				  )
				{
					temp.appendTextID("core.tcommand.5"); //Cannot move last army to garrison
				}
				else
				{
					temp.appendTextID("core.tcommand.6"); //Move %s
					temp.replaceNameSingular(owner->getSelection()->creature->getId());
				}
			}
			else
			{
				temp.appendTextID("core.tcommand.11"); //Empty
			}
		}
		if(const auto * source = owner->getSelection(); source && source != this && source->creature)
		{
			temp.appendRawString(" — " + UIHelper::armySlotProblem(getObj(), ID, source->creature->getId()));
		}
		// Troops change hands here, so a stack that has marched says how much of today's march it has left.
		ENGINE->statusbar()->write(newHorizonsMarchLeft::withMarchLeft(temp.toString(&GAME->translator()) + fightingText(),
			creature ? myStack : nullptr, GAME->interface()->cb->getCalendar().getCurrentDay()));
	}
	else
	{
		ENGINE->statusbar()->clear();
	}
}

const CArmedInstance * CGarrisonSlot::getObj() const
{
	return owner->army(upg);
}

bool CGarrisonSlot::our() const
{
	return owner->isArmyOwned(upg);
}

bool CGarrisonSlot::ally() const
{
	if(!getObj())
		return false;

	return PlayerRelations::ALLIES == GAME->interface()->cb->getPlayerRelations(GAME->interface()->playerID, getObj()->tempOwner);
}

std::function<void()> CGarrisonSlot::getDismiss() const
{
	const bool canDismiss = !commandLocked() && !mineDefenderLocked() && getObj()->tempOwner == GAME->interface()->playerID
		&& (getObj()->stacksCount() > 1 ||
			!getObj()->needsLastStack());

	return canDismiss ? [this]()
	{
		GAME->interface()->cb->dismissCreature(getObj(), ID);
	} : (std::function<void()>)nullptr;
}

/// The creature slot has been clicked twice, therefore the creature info should be shown
/// @return Whether the view should be refreshed
bool CGarrisonSlot::viewInfo()
{
	if(mineDefenderLocked())
	{
		owner->selectSlot(nullptr);
		owner->setSplittingMode(false);
		for(const auto & button : owner->splitButtons)
			button->block(true);
		ENGINE->windows().createAndPushWindow<CStackWindow>(myStack, false);
		return true;
	}
	UpgradeInfo pom(ID.getNum());
	GAME->interface()->cb->fillUpgradeInfo(getObj(), ID, pom);

	bool canUpgrade = !mineDefenderLocked() && getObj()->tempOwner == GAME->interface()->playerID && pom.canUpgrade(); //upgrade is possible
	std::function<void(CreatureID)> upgr = nullptr;
	auto dism = getDismiss();
	if(canUpgrade) upgr = [this](CreatureID newID)
	{
		if(UIHelper::checkArmySlot(getObj(), ID, newID))
			GAME->interface()->cb->upgradeCreature(getObj(), ID, newID);
	};

	owner->selectSlot(nullptr);
	owner->setSplittingMode(false);

	for(auto & elem : owner->splitButtons)
		elem->block(true);

	redraw();
	ENGINE->windows().createAndPushWindow<CStackWindow>(myStack, dism, pom, upgr);
	return true;
}

/// The selection is empty, therefore the creature should be moved
/// @return Whether the view should be refreshed
bool CGarrisonSlot::highlightOrDropArtifact()
{
	bool artSelected = false;
	if (auto chw = ENGINE->windows().topWindow<CWindowWithArtifacts>()) //dirty solution
	{
		const auto pickedArtInst = chw->getPickedArtifact();

		if(pickedArtInst)
		{
			const auto * srcHero = chw->getHeroPickedArtifact();
			artSelected = true;
			if (myStack) // try dropping the artifact only if the slot isn't empty
			{
				ArtifactLocation src(srcHero->id, ArtifactPosition::TRANSITION_POS);
				ArtifactLocation dst(getObj()->id, ArtifactPosition::CREATURE_SLOT);
				dst.creature = getSlot();

				if(pickedArtInst->canBePutAt(myStack, ArtifactPosition::CREATURE_SLOT, true))
				{	//equip clicked stack
					if(auto dstArt = myStack->getArt(ArtifactPosition::CREATURE_SLOT))
					{
						//creature can wear only one active artifact
						//if we are placing a new one, the old one will be returned to the hero's backpack
						GAME->interface()->cb->swapArtifacts(dst, ArtifactLocation(srcHero->id,
							ArtifactUtils::getArtBackpackPosition(srcHero, dstArt->getTypeId())));
					}
					GAME->interface()->cb->swapArtifacts(src, dst);
				}
			}
		}
	}
	if (!artSelected && creature)
	{
		owner->selectSlot(this);
		if(creature)
		{
			for(auto & elem : owner->splitButtons)
				elem->block(!our());
		}
	}
	redraw();
	return true;
}

/// The creature is only being partially moved
/// @return Whether the view should be refreshed
bool CGarrisonSlot::split()
{
	const CGarrisonSlot * selection = owner->getSelection();
	owner->setSplittingMode(false);

	int minLeft=0;
	int minRight=0;

	if(upg != selection->upg) // not splitting within same army
	{
		if(selection->getObj()->stacksCount() == 1 // we're splitting away the last stack
			&& selection->getObj()->needsLastStack() )
		{
			minLeft = 1;
		}
		// destination army can't be emptied, unless we're rebalancing two stacks of same creature
		if(getObj()->stacksCount() == 1
			&& selection->creature == creature
			&& getObj()->needsLastStack() )
		{
			minRight = 1;
		}
	}

	int countLeft = selection->myStack ? selection->myStack->getCount() : 0;
	int countRight = myStack ? myStack->getCount() : 0;

	auto splitFunctor = [this, selection, countLeft, countRight](int amountLeft, int amountRight)
	{
		if(amountLeft > countLeft && amountRight < countRight)
			owner->splitStacks(this, owner->army(selection->upg), selection->ID, amountLeft);
		else if(amountLeft < countLeft && amountRight > countRight)
			owner->splitStacks(selection, owner->army(upg), ID, amountRight);
	};

	auto ownerPresentation = [](const CArmedInstance * army, SlotID slot)
	{
		CSplitWindowOwner owner;
		owner.army = army;
		owner.slot = slot;
		if(!army)
			return owner;
		const std::string name = army->getObjectName().toString(&GAME->translator());
		if(dynamic_cast<const CGHeroInstance *>(army))
			owner.label = "Hero: " + name;
		else
			owner.label = name.empty() ? std::string("Garrison") : "Garrison: " + name;
		return owner;
	};
	ENGINE->windows().createAndPushWindow<CSplitWindow>(selection->creature, splitFunctor,
		minLeft, minRight, countLeft, countRight,
		ownerPresentation(owner->army(selection->upg), selection->ID), ownerPresentation(owner->army(upg), ID));
	return true;
}

bool CGarrisonSlot::mustForceReselection() const
{
	const CGarrisonSlot * selection = owner->getSelection();
	bool withAlly = selection->our() ^ our();

	// not our turn - actions are blocked
	if (!GAME->interface()->makingTurn)
		return true;

	// Attempt to take creatures from ally (select theirs first)
	if (!selection->our())
		return true;
	
	if (!creature || !selection->creature)
		return false;

	// Attempt to swap creatures with ally (select ours first)
	if (selection->creature != creature && withAlly)
		return true;

	// Adding or merging units into a locked garrison is allowed, but swapping would remove its stack.
	if (!owner->removableUnits && selection->upg == EGarrisonType::LOWER && upg == EGarrisonType::UPPER)
		return selection->creature != creature;
	return false;
}

void CGarrisonSlot::showPopupWindow(const Point & cursorPosition)
{
	if(creature)
	{
		ENGINE->windows().createAndPushWindow<CStackWindow>(myStack, true);
	}
}

void CGarrisonSlot::clickPressed(const Point & cursorPosition)
{
		if(mineDefenderLocked())
		{
			if(myStack)
				viewInfo();
			return;
		}
		if(commandLocked())
			return;
		bool refr = false;
		const CGarrisonSlot * selection = owner->getSelection();

		if(!selection)
		{
			refr = highlightOrDropArtifact(); // Affects selection
			handleSplittingShortcuts();
		}
		else if(selection == this)
		{
			if(!handleSplittingShortcuts())
				refr = viewInfo(); // Affects selection
		}
		else if(owner->showStackTransferError(selection))
		{
			refr = true;
		}
		// Re-highlight if troops aren't removable or not ours.
		else if (mustForceReselection())
		{
			if(creature)
				owner->selectSlot(this);
			owner->redraw();
			refr = true;
		}
		else
		{
			const CArmedInstance * selectedObj = owner->army(selection->upg);
			if(!owner->checkCommandSwap(selectedObj, getObj(), selection->ID, ID))
				return;
			bool lastHeroStackSelected = false;
			if(selectedObj->stacksCount() == 1
				&& owner->getSelection()->upg != upg
				&& selectedObj->needsLastStack())
			{
				lastHeroStackSelected = true;
			}

			const auto * army = owner->army(upg);
			const SlotID from = selection->ID;
			const SlotID to = ID;
			if((owner->getSplittingMode() || ENGINE->isKeyboardShiftDown()) // split window
				&& (!creature || creature == selection->creature))
			{
				refr = split();
			}
			else if(lastHeroStackSelected && selection->myStack->getCount() <= 1
				&& (!creature || creature == selection->creature))
			{
				GAME->interface()->showInfoDialog(LIBRARY->generaltexth->translate("core.tcommand.5"));
			}
			else if(!creature && lastHeroStackSelected) // whole-stack intent reserves the last creature on the server
			{
				marchLeftWarning::confirm(marchLeftWarning::move(selectedObj, from, army, to),
					[selectedObj, army, from, to]() { GAME->interface()->cb->mergeOrSwapStacks(selectedObj, army, from, to); });
			}
			else if(creature != selection->creature) // swap
			{
				marchLeftWarning::confirm(marchLeftWarning::swap(selectedObj, from, army, to),
					[selectedObj, army, from, to]() { GAME->interface()->cb->swapCreatures(army, selectedObj, to, from); });
			}
			else // merge
			{
				marchLeftWarning::confirm(marchLeftWarning::move(selectedObj, from, army, to),
					[selectedObj, army, from, to]() { GAME->interface()->cb->mergeStacks(selectedObj, army, from, to); });
			}
		}
		if(refr)
		{
			// Refresh Statusbar
			hover(false);
			hover(true);
		}
}

void CGarrisonSlot::gesture(bool on, const Point & initialPosition, const Point & finalPosition)
{
	if(!on)
		return;
	if(commandLocked() || mineDefenderLocked())
		return;

	if(!myStack)
		return;

	if (!settings["input"]["radialWheelGarrisonSwipe"].Bool())
		return;

	if(ENGINE->windows().topWindow<CIntObject>()->isPopupWindow())
		return;

	bool stackExists = myStack != nullptr;
	bool hasSameUnit = stackExists && !owner->army(upg)->getCreatureSlots(myStack->getCreature(), ID).empty();
	bool hasOwnEmptySlots = stackExists && owner->getEmptySlot(upg, creature->getId()) != SlotID();
	bool exchangeMode = stackExists && owner->upperArmy() && owner->lowerArmy();
	bool hasOtherEmptySlots = exchangeMode && owner->getEmptySlot(upg == EGarrisonType::UPPER
		? EGarrisonType::LOWER : EGarrisonType::UPPER, creature->getId()) != SlotID();
	bool hasAnyEmptySlots = hasOtherEmptySlots || hasOwnEmptySlots;

	std::vector<RadialMenuConfig> menuElements = {
		{ RadialMenuConfig::ITEM_NW, hasSameUnit, "stackMerge", "vcmi.radialWheel.mergeSameUnit", [this](){owner->bulkMergeStacks(this);} },
		{ RadialMenuConfig::ITEM_NE, hasOwnEmptySlots, "stackFillOne", "vcmi.radialWheel.fillSingleUnit", [this](){owner->bulkSplitStack(this);} },
		{ RadialMenuConfig::ITEM_WW, hasOwnEmptySlots, "stackSplitOne", "vcmi.radialWheel.splitSingleUnit", [this](){splitIntoParts(this->getGarrison(), 1); } },
		{ RadialMenuConfig::ITEM_EE, hasOwnEmptySlots, "stackSplitEqual", "vcmi.radialWheel.splitUnitEqually", [this](){owner->bulkSplitAndRebalanceStack(this);} },
		{ RadialMenuConfig::ITEM_SW, hasOtherEmptySlots, "heroMove", "vcmi.radialWheel.moveUnit", [this](){owner->moveStackToAnotherArmy(this);} },
		{ RadialMenuConfig::ITEM_SE, hasAnyEmptySlots, "heroSwap", "vcmi.radialWheel.splitUnit", [this](){ owner->selectSlot(this); owner->splitClick();} },
	};

	if (hasAnyEmptySlots || hasSameUnit)
		ENGINE->windows().createAndPushWindow<RadialMenu>(pos.center(), menuElements);
}

void CGarrisonSlot::update()
{
	leadershipReadout.invalidate();
	if(getObj() != nullptr)
	{
		addUsedEvents(LCLICK | SHOW_POPUP | GESTURE | HOVER);
		myStack = getObj()->getStackPtr(ID);
		creature = myStack ? myStack->getCreature() : nullptr;
	}
	else
	{
		removeUsedEvents(LCLICK | SHOW_POPUP | GESTURE | HOVER);
		myStack = nullptr;
		creature = nullptr;
	}

	if(creature)
	{
		creatureImage->enable();
		creatureImage->setFrame(creature->getIconIndex());

		const bool stackArtifactIndicationEnabled = GAME->interface()->cb->getSettings().getBoolean(EGameSettings::MODULE_STACK_ARTIFACT_INDICATION);
		const auto * equippedArtifact = myStack->getArt(ArtifactPosition::CREATURE_SLOT);
		if(stackArtifactIndicationEnabled && equippedArtifact)
		{
			artifactBackgroundImage->enable();
			artifactImage->enable();
			artifactImage->setFrame(equippedArtifact->getTypeId().toArtifact()->getIconIndex());
		}
		else
		{
			artifactBackgroundImage->disable();
			artifactImage->disable();
		}

		stackCount->enable();
		stackCount->setText(TextOperations::formatMetric(myStack->getCount(), 4));
	}
	else
	{
		creatureImage->disable();
		artifactBackgroundImage->disable();
		artifactImage->disable();
		stackCount->disable();
	}
	if(marchIndicator)
		marchIndicator->update(creature ? myStack : nullptr, GAME->interface()->cb->getCalendar().getCurrentDay());
}

CGarrisonSlot::CGarrisonSlot(CGarrisonInt * Owner, int x, int y, SlotID IID, EGarrisonType Upg, const CStackInstance * creature_)
	: ID(IID),
	owner(Owner),
	myStack(creature_),
	creature(creature_ ? creature_->getCreature() : nullptr),
	upg(Upg)
{
	OBJECT_CONSTRUCTION;

	pos.x += x;
	pos.y += y;
	setRedrawParent(true);

	AnimationPath imgName = AnimationPath::builtin(owner->smallIcons ? "cprsmall" : "TWCRPORT");

	creatureImage = std::make_shared<CAnimImage>(imgName, 0);
	creatureImage->disable();

	const Point artifactIconSize = Owner->smallIcons ? Point(14, 14) : Point(22, 22);
	artifactBackgroundImage = std::make_shared<CPicture>(ImagePath::builtin(Owner->smallIcons ? "stackArtifactIndicatorSmall.png" : "stackArtifactIndicatorLarge.png"));
	artifactBackgroundImage->disable();

	artifactImage = std::make_shared<CAnimImage>(AnimationPath::builtin("artifact"), 0, 0, 0, 0);
	artifactImage->setScale(artifactIconSize);
	artifactImage->disable();

	selectionImage = std::make_shared<CAnimImage>(imgName, 1);
	selectionImage->disable();
	selectionImage->center(creatureImage->pos.center());

	if(Owner->smallIcons)
	{
		pos.w = 32;
		pos.h = 32;
	}
	else
	{
		pos.w = 58;
		pos.h = 64;
	}

	int labelPosW = pos.w;
	int labelPosH = pos.h;

	if(Owner->layout == CGarrisonInt::ESlotsLayout::REVERSED_TWO_ROWS) //labels under icon
	{
		labelPosW = pos.w / 2 + 1;
		labelPosH += 7;
	}
	ETextAlignment labelAlignment = Owner->layout == CGarrisonInt::ESlotsLayout::REVERSED_TWO_ROWS
			? ETextAlignment::CENTER
			: ETextAlignment::BOTTOMRIGHT;

	stackCount = std::make_shared<CLabel>(labelPosW, labelPosH, owner->smallIcons ? FONT_TINY : FONT_MEDIUM, labelAlignment, Colors::WHITE);
	marchIndicator = std::make_shared<MarchLeftIndicator>(Point(pos.w, pos.h));

	update();
}

void CGarrisonSlot::splitIntoParts(EGarrisonType type, int amount)
{
	auto empty = owner->getEmptySlot(type, creature->getId());

	if(empty == SlotID())
		return;

	owner->splitStacks(this, owner->army(type), empty, amount);
}

bool CGarrisonSlot::handleSplittingShortcuts()
{
	if(commandLocked() || mineDefenderLocked())
		return true;
	const bool isAlt = ENGINE->isKeyboardAltDown();
	const bool isLShift = ENGINE->isKeyboardShiftDown();
	const bool isLCtrl = ENGINE->isKeyboardCmdDown();

	if(!isAlt && !isLShift && !isLCtrl)
		return false; // This is only case when return false

	auto selected = owner->getSelection();
	if(!selected)
		return true; // Some Shortcusts are pressed but there are no appropriate actions

	auto units = selected->myStack->getCount();
	if(units < 1)
		return true;

	if (isLShift && isLCtrl && isAlt)
	{
		owner->bulkMoveArmy(selected);
	}
	else if(isLCtrl && isAlt)
	{
		owner->moveStackToAnotherArmy(selected);
	}
	else if(isLShift && isAlt)
	{
		auto dismiss = getDismiss();
		if(dismiss)
			GAME->interface()->showYesNoDialog(LIBRARY->generaltexth->allTexts[12], dismiss, nullptr);
	}
	else if(isAlt)
	{
		owner->bulkMergeStacks(selected);
	}
	else
	{
		if(units <= 1)
			return true;

		if(isLCtrl && isLShift)
			owner->bulkSplitStack(selected);
		else if(isLShift)
			owner->bulkSplitAndRebalanceStack(selected);
		else
			splitIntoParts(selected->upg, 1); // LCtrl
	}
	return true;
}

void CGarrisonInt::addSplitBtn(std::shared_ptr<CButton> button)
{
	addChild(button.get());
	splitButtons.push_back(button);
	button->block(getSelection() == nullptr);
}

void CGarrisonInt::createSlots()
{
	availableSlots.clear();

	int distance = interx + (smallIcons ? 32 : 58);
	for(auto i : { EGarrisonType::UPPER, EGarrisonType::LOWER })
	{
		Point offset = garOffset * static_cast<int>(i);
		for(int j = 0; j < 7; j++)
		{
			Point position(offset.x + (j*distance), offset.y);

			if(layout == ESlotsLayout::TWO_ROWS && j >= 4)
			{
				position += Point(-126, 37);
			}
			else if(layout == ESlotsLayout::REVERSED_TWO_ROWS)
			{
				if(j >= 3)
				{
					position += Point(-90, 49);
				}
				else
				{
					position += Point(36, 0);
				}
			}
			SlotID slot(j);
			availableSlots.push_back(std::make_shared<CGarrisonSlot>(this, position.x, position.y, slot, i, army(i) ? army(i)->getStackPtr(slot) : nullptr));
		}
	}
}

void CGarrisonInt::recreateSlots()
{
	selectSlot(nullptr);
	setSplittingMode(false);

	for(auto & elem : splitButtons)
		elem->block(true);

	for(auto slot : availableSlots)
		slot->update();
}

void CGarrisonInt::splitClick()
{
	if(!getSelection() || getSelection()->commandLocked())
		return;

	if(!getSplittingMode() && showStackTransferError(getSelection()))
		return;

	setSplittingMode(!getSplittingMode());
	redraw();
}

void CGarrisonInt::splitStacks(const CGarrisonSlot * from, const CArmedInstance * armyDest, SlotID slotDest, int amount )
{
	if(showStackTransferError(from))
		return;
	const TQuantity transferAmount = amount - armyDest->getStackCount(slotDest);
	if(transferAmount <= 0)
		return;
	if(from->commandLocked() || mineDefenderSlot(armyDest, slotDest)
		|| !UIHelper::checkArmySlot(armyDest, slotDest, from->creature->getId()))
		return;

	const auto * source = armedObjs[from->upg];
	const SlotID sourceSlot = from->ID;
	marchLeftWarning::confirm(marchLeftWarning::move(source, sourceSlot, armyDest, slotDest),
		[source, armyDest, sourceSlot, slotDest, amount]()
		{ GAME->interface()->cb->splitStack(source, armyDest, sourceSlot, slotDest, amount); });
}

bool CGarrisonInt::checkSelected(const CGarrisonSlot * selected, TQuantity min) const
{
	return selected && !selected->commandLocked() && !selected->mineDefenderLocked() && selected->myStack
		&& selected->myStack->getCount() > min && selected->creature;
}

bool CGarrisonInt::isStackTransferLocked(const CGarrisonSlot * selected) const
{
	return selected && (selected->mineDefenderLocked()
		|| (!removableUnits && selected->upg == EGarrisonType::UPPER));
}

bool CGarrisonInt::showStackTransferError(const CGarrisonSlot * selected) const
{
	if(!isStackTransferLocked(selected))
		return false;

	GAME->interface()->showInfoDialog(LIBRARY->generaltexth->translate("vcmi.garrison.cannotMoveUnit"));
	return true;
}

void CGarrisonInt::moveStackToAnotherArmy(const CGarrisonSlot * selected)
{
	if(!checkSelected(selected))
		return;

	const auto srcArmyType = selected->upg;
	const auto destArmyType = srcArmyType == EGarrisonType::UPPER
		? EGarrisonType::LOWER
		: EGarrisonType::UPPER;

	if(showStackTransferError(selected))
		return;

	auto srcArmy = armedObjs[srcArmyType];
	auto destArmy = armedObjs[destArmyType];

	if(!destArmy)
		return;

	const bool isLastStack = srcArmy->stacksCount() == 1 && srcArmy->needsLastStack();
	if(isLastStack && selected->myStack->getCount() <= 1)
	{
		GAME->interface()->showInfoDialog(LIBRARY->generaltexth->translate("core.tcommand.5"));
		return;
	}

	auto destSlot = newHorizonsHeroes::recruitmentSlot(destArmy, selected->creature->getId());
	if(mineDefenderSlot(destArmy, destSlot))
	{
		destSlot = SlotID();
		for(const auto & [slot, stack] : destArmy->Slots())
			if(stack->getCreatureID() == selected->creature->getId() && !mineDefenderSlot(destArmy, slot))
			{
				destSlot = slot;
				break;
			}
		if(destSlot == SlotID())
			destSlot = getEmptySlot(destArmyType, selected->creature->getId());
	}

	if(destSlot == SlotID())
		return;

	const auto srcSlot = selected->ID;
	const bool isDestSlotEmpty = !destArmy->getStackCount(destSlot);

	if(isDestSlotEmpty && !destArmy->getStackCount(srcSlot)
		&& UIHelper::armySlotProblem(destArmy, srcSlot, selected->creature->getId()).empty())
		destSlot = srcSlot; // Same place is more preferable

	const auto send = [srcArmy, destArmy, srcSlot, destSlot, isDestSlotEmpty, isLastStack]()
	{
		if(!isDestSlotEmpty)
		{
			GAME->interface()->cb->mergeStacks(srcArmy, destArmy, srcSlot, destSlot);
		}
		else if(isLastStack)
		{
			// The authoritative server reserves the source's last creature.
			GAME->interface()->cb->mergeOrSwapStacks(srcArmy, destArmy, srcSlot, destSlot);
		}
		else
		{
			GAME->interface()->cb->swapCreatures(srcArmy, destArmy, srcSlot, destSlot);
		}
	};
	marchLeftWarning::confirm(marchLeftWarning::move(srcArmy, srcSlot, destArmy, destSlot), send);
}

CGarrisonInt::CGarrisonInt(const Point & position, int inx, const Point & garsOffset, const CArmedInstance * s1, const CArmedInstance * s2, bool _removableUnits, bool smallImgs, ESlotsLayout _layout)
	: highlighted(nullptr)
	, inSplittingMode(false)
	, interx(inx)
	, garOffset(garsOffset)
	, smallIcons(smallImgs)
	, removableUnits(_removableUnits)
	, layout(_layout)
{
	OBJECT_CONSTRUCTION;

	setArmy(s1, EGarrisonType::UPPER);
	setRedrawParent(true);
	setArmy(s2, EGarrisonType::LOWER);
	pos += position;
	createSlots();
}

const CGarrisonSlot * CGarrisonInt::getSelection() const
{
	return highlighted;
}

void CGarrisonInt::selectSlot(CGarrisonSlot *slot)
{
	if(slot != highlighted)
	{
		if(highlighted)
			highlighted->setHighlight(false);

		highlighted = slot;
		for(auto button : splitButtons)
			button->block(highlighted == nullptr || !slot->our());

		if(highlighted)
			highlighted->setHighlight(true);
	}
}

void CGarrisonInt::setSplittingMode(bool on)
{
	assert(on == false || highlighted != nullptr); //can't be in splitting mode without selection

	if(inSplittingMode || on)
	{
		for(auto slot : availableSlots)
		{
			if(slot.get() != getSelection())
				slot->setHighlight(on && !slot->commandLocked() && !slot->mineDefenderLocked() && (slot->our() || slot->ally())
					&& (slot->creature == nullptr || slot->creature == getSelection()->creature)
					&& UIHelper::armySlotProblem(slot->getObj(), slot->ID, getSelection()->creature->getId()).empty());
		}
		inSplittingMode = on;
	}
}

bool CGarrisonInt::getSplittingMode()
{
	return inSplittingMode;
}

SlotID CGarrisonInt::getEmptySlot(EGarrisonType type, CreatureID creature) const
{
	assert(army(type));
	if(!army(type))
		return SlotID();
	for(const auto & slot : availableSlots)
		if(slot->upg == type && !slot->creature && !slot->commandLocked() && !slot->mineDefenderLocked()
			&& (creature == CreatureID::NONE || UIHelper::armySlotProblem(army(type), slot->ID, creature).empty()))
			return slot->ID;
	return SlotID();
}

bool CGarrisonInt::hasEmptySlot(EGarrisonType type) const
{
	return getEmptySlot(type) != SlotID();
}

const CArmedInstance * CGarrisonInt::upperArmy() const
{
	return army(EGarrisonType::UPPER);
}

const CArmedInstance * CGarrisonInt::lowerArmy() const
{
	return army(EGarrisonType::LOWER);
}

const CArmedInstance * CGarrisonInt::army(EGarrisonType which) const
{
	if(armedObjs.count(which))
		return armedObjs.at(which);
	return nullptr;
}

bool CGarrisonInt::isArmyOwned(EGarrisonType which) const
{
	const auto * object = army(which);

	if (!object)
		return false;

	if (object->tempOwner == GAME->interface()->playerID)
		return true;

	if (object->tempOwner == PlayerColor::UNFLAGGABLE)
		return true;

	return false;
}

void CGarrisonInt::setArmy(const CArmedInstance * army, EGarrisonType type)
{
	armedObjs[type] = army;
}
