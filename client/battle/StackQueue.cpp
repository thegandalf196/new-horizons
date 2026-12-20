/*
 * StackQueue.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "StackQueue.h"
#include "../widgets/SupportEquipmentPresentation.h"

#include "BattleActionsController.h"
#include "BattleFieldController.h"
#include "BattleInterface.h"
#include "BattleSiegeController.h"
#include "BattleStacksController.h"
#include "ElementalTidePresentation.h"

#include "../GameEngine.h"
#include "../gui/WindowHandler.h"
#include "../render/Colors.h"
#include "render/Canvas.h"
#include "render/IFont.h"
#include "render/IImage.h"
#include "render/IRenderHandler.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../windows/CCreatureWindow.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsFrozen.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/TextOperations.h"

namespace
{
std::string queueActivationHelp(newHorizonsQueueActivationStatus::Origin origin)
{
	switch(origin)
	{
		case newHorizonsQueueActivationStatus::Origin::MORALE:
			return LIBRARY->generaltexth->translate("new-horizons.combat.queueExtraMorale");
		case newHorizonsQueueActivationStatus::Origin::QUARTERMASTER:
			return LIBRARY->generaltexth->translate("new-horizons.combat.queueExtraQuartermaster");
		case newHorizonsQueueActivationStatus::Origin::SECOND_WIND:
			return LIBRARY->generaltexth->translate("new-horizons.combat.queueExtraSecondWind");
		default:
			return {};
	}
}
}

StackQueue::StackQueue(bool Embedded, BattleInterface & owner)
	: owner(owner)
	, embedded(Embedded)
{
	OBJECT_CONSTRUCTION;

	uint32_t queueSize = QUEUE_SIZE_BIG;

	if(embedded)
	{
		int32_t queueSmallOutsideYOffset = 65;
		bool queueSmallOutside = settings["battle"]["queueSmallOutside"].Bool() && (pos.y - queueSmallOutsideYOffset) >= 0;
		queueSize = std::clamp(static_cast<int>(settings["battle"]["queueSmallSlots"].Float()), 1, queueSmallOutside ? ENGINE->screenDimensions().x / 41 : 19);

		pos.w = queueSize * 41;
		pos.h = 49;
		pos.x += parent->pos.w/2 - pos.w/2;
		pos.y += queueSmallOutside ? -queueSmallOutsideYOffset : 10;
	}
	else
	{
		pos.w = 800;
		pos.h = 85;
		pos.x += 0;
		pos.y -= pos.h;

		background = std::make_shared<CFilledTexture>(ImagePath::builtin("DIBOXBCK"), Rect(0, 0, pos.w, pos.h));
	}

	stackBoxes.resize(queueSize);
	for (int i = 0; i < stackBoxes.size(); i++)
	{
		stackBoxes[i] = std::make_shared<StackBox>(this);
		stackBoxes[i]->moveBy(Point(1 + (embedded ? 41 : 80) * i, 0));
	}
}

void StackQueue::show(Canvas & to)
{
	// the battlefield erases its own area every frame, so only a queue above it must repaint
	if(embedded && owner.fieldController && pos.intersectionTest(owner.fieldController->pos))
		showAll(to);
	CIntObject::show(to);
}

void StackQueue::update()
{
	std::vector<battle::Units> queueData;

	owner.getBattle()->battleGetTurnOrder(queueData, stackBoxes.size(), 0);

	size_t boxIndex = 0;
	ui32 tmpTurn = -1;

	for(size_t turn = 0; turn < queueData.size() && boxIndex < stackBoxes.size(); turn++)
	{
		for(size_t unitIndex = 0; unitIndex < queueData[turn].size() && boxIndex < stackBoxes.size(); boxIndex++, unitIndex++)
		{
			ui32 currentTurn = owner.round + turn;
			stackBoxes[boxIndex]->setUnit(queueData[turn][unitIndex], turn,
				tmpTurn != currentTurn && owner.round != 0 && (!embedded || tmpTurn != -1) ? (std::optional<ui32>)currentTurn : std::nullopt,
				boxIndex);
			tmpTurn = currentTurn;
		}
	}

	for(; boxIndex < stackBoxes.size(); boxIndex++)
		stackBoxes[boxIndex]->setUnit(nullptr, 0, std::nullopt, boxIndex);

	redraw();
}

int32_t StackQueue::getSiegeShooterIconID() const
{
	return owner.siegeController->getSiegedTown()->getFactionID().getNum();
}

std::optional<uint32_t> StackQueue::getHoveredUnitIdIfAny() const
{
	for(const auto & stackBox : stackBoxes)
	{
		if(stackBox->isHovered())
		{
			return stackBox->getBoundUnitID();
		}
	}

	return std::nullopt;
}

StackQueue::StackBox::StackBox(StackQueue * owner)
	: CIntObject(LCLICK | SHOW_POPUP | HOVER)
	, owner(owner)
{
	OBJECT_CONSTRUCTION;
	background = std::make_shared<CPicture>(ImagePath::builtin(owner->embedded ? "StackQueueSmall" : "StackQueueLarge"));

	pos.w = background->pos.w;
	pos.h = background->pos.h;

	if(owner->embedded)
	{
		icon = std::make_shared<CAnimImage>(AnimationPath::builtin("CPRSMALL"), 0, 0, 5, 2);
		amount = std::make_shared<CLabel>(pos.w/2, pos.h - 7, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
		roundRect = std::make_shared<TransparentFilledRectangle>(Rect(0, 0, 2, 48), ColorRGBA(0, 0, 0, 255), ColorRGBA(0, 255, 0, 255));
	}
	else
	{
		icon = std::make_shared<CAnimImage>(AnimationPath::builtin("TWCRPORT"), 0, 0, 9, 1);
		amount = std::make_shared<CLabel>(pos.w/2, pos.h - 8, FONT_MEDIUM, ETextAlignment::CENTER, Colors::WHITE);
		roundRect = std::make_shared<TransparentFilledRectangle>(Rect(0, 0, 15, 18), ColorRGBA(0, 0, 0, 255), ColorRGBA(241, 216, 120, 255));
		round = std::make_shared<CLabel>(6, 9, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);

		Point iconPos(pos.w - 16, pos.h - 16);

		defendIcon = std::make_shared<CPicture>(ImagePath::builtin("battle/QueueDefend"), iconPos);
		holdingIcon = std::make_shared<CPicture>(ImagePath::builtin("battle/queueHolding"), iconPos);
		waitIcon = std::make_shared<CPicture>(ImagePath::builtin("battle/QueueWait"), iconPos);

		defendIcon->setEnabled(false);
		holdingIcon->setEnabled(false);
		waitIcon->setEnabled(false);
	}

	extraActivation = std::make_shared<CLabel>(pos.w - 7, owner->embedded ? 7 : 9,
		FONT_SMALL, ETextAlignment::CENTER, Colors::YELLOW, "");
	extraActivation->setEnabled(false);
	roundRect->disable();
}

void StackQueue::StackBox::setUnit(const battle::Unit * unit, size_t turn, std::optional<ui32> currentTurn, size_t queueIndex)
{
	if(isHovered() && !frozenHelp.empty())
		ENGINE->statusbar()->clearIfMatching(frozenHelp);
	frozenHelp = unit && unit->alive() && newHorizonsFrozen::isFrozen(*unit)
		? LIBRARY->generaltexth->translate("new-horizons.combat.frozen.queue") : std::string();
	// Tide bonuses last one round: only this round's cards carry the badge.
	const auto riddenTide = unit && unit->alive() && turn == 0
		? newHorizonsElementalTides::ridingTide(*unit, 0) : std::nullopt;
	tideBadge = riddenTide ? owner->tideBadgeImage(static_cast<size_t>(*riddenTide)) : nullptr;
	if(unit)
	{
		boundUnitID = unit->unitId();
		background->setPlayerColor(unit->unitOwner());
		icon->visible = true;

		// temporary code for mod compatibility:
		// first, set icon that should definitely exist (arrow tower icon in base vcmi mod)
		// second, try to switch to icon that should be provided by mod
		// if mod is not up to date and does have arrow tower icon yet - second setFrame call will fail and retain previously set image
		// for 1.2 release & later next line should be moved into 'else' block
		const auto queueBattle = owner->owner.getBattle();
		icon->setFrame(queueBattle ? supportEquipmentPresentation::unitIconIndex(*queueBattle, *unit) : unit->creatureIconIndex(), 0);
		if(unit->isTurret())
			icon->setFrame(owner->getSiegeShooterIconID(), 1);

		roundRect->setEnabled(currentTurn.has_value());
		if(!owner->embedded)
			round->setEnabled(currentTurn.has_value());

		amount->setText(TextOperations::formatMetric(unit->getCount(), 4));
		if(currentTurn && !owner->embedded)
		{
			std::string tmp = std::to_string(*currentTurn);
			const auto & font = ENGINE->renderHandler().loadFont(FONT_SMALL);
			int len = font->getStringWidth(tmp);
			roundRect->pos.w = len + 6;
			round->pos = Rect(roundRect->pos.center().x, roundRect->pos.center().y, 0, 0);
			round->setText(tmp);
		}

		if(!owner->embedded)
		{
			bool defended = unit->defended(turn) || (turn > 0 && unit->defended(turn - 1));
			bool holding = unit->holding(turn) || (turn > 0 && unit->holding(turn - 1));
			bool waited = unit->waited(turn) && !defended;

			holdingIcon->setEnabled(holding);
			defendIcon->setEnabled(defended && !holding);
			waitIcon->setEnabled(waited);
		}

		const auto battle = owner->owner.getBattle();
		const auto * activeUnit = battle ? battle->battleActiveUnit() : nullptr;
		const auto & activationStatus = owner->owner.getQueueActivationStatus();
		const bool currentEntry = battle && activeUnit && activationStatus.round == battle->battleGetRound()
			&& activeUnit->unitId() == unit->unitId()
			&& newHorizonsQueueActivationStatus::marksCurrentEntry(activationStatus, unit->unitId(), queueIndex);
		setExtraActivation(currentEntry ? activationStatus.origin : newHorizonsQueueActivationStatus::Origin::NONE);
	}
	else
	{
		boundUnitID = std::nullopt;
		background->setPlayerColor(PlayerColor::NEUTRAL);
		icon->visible = false;
		icon->setFrame(0);
		amount->setText("");
		if(!owner->embedded)
		{
			defendIcon->setEnabled(false);
			holdingIcon->setEnabled(false);
			waitIcon->setEnabled(false);
		}
		setExtraActivation(newHorizonsQueueActivationStatus::Origin::NONE);
	}
	if(isHovered())
		hover(true);
}

void StackQueue::StackBox::setExtraActivation(newHorizonsQueueActivationStatus::Origin origin)
{
	const auto nextHelp = queueActivationHelp(origin);
	if(nextHelp == extraActivationHelp)
	{
		extraActivation->setEnabled(!nextHelp.empty());
		extraActivation->setText(nextHelp.empty() ? "" : "+");
		return;
	}

	if(isHovered() && !extraActivationHelp.empty())
		ENGINE->statusbar()->clearIfMatching(extraActivationHelp);

	extraActivationHelp = nextHelp;
	extraActivation->setEnabled(!extraActivationHelp.empty());
	extraActivation->setText(extraActivationHelp.empty() ? "" : "+");
	if(isHovered() && !extraActivationHelp.empty())
		ENGINE->statusbar()->write(extraActivationHelp);
}

std::optional<uint32_t> StackQueue::StackBox::getBoundUnitID() const
{
	return boundUnitID;
}

bool StackQueue::StackBox::isBoundUnitHighlighted() const
{
	auto unitIdsToHighlight = owner->owner.stacksController->getHoveredStacksUnitIds();
	return vstd::contains(unitIdsToHighlight, getBoundUnitID());
}

void StackQueue::StackBox::showAll(Canvas & to)
{
	CIntObject::showAll(to);
	drawTideBadge(to);
	drawFrozenBadge(to);

	if(isBoundUnitHighlighted())
		to.drawBorder(background->pos, Colors::CYAN, 2);
}

void StackQueue::StackBox::drawTideBadge(Canvas & to) const
{
	if(!tideBadge)
		return;
	// The large card shares the wait/defend slot, stepping left when one shows.
	const int size = elementalTidePresentation::badgeSize();
	Point at(pos.x + 3, pos.y + 1);
	if(!owner->embedded)
	{
		const bool slotTaken = (waitIcon && !waitIcon->isDisabled())
			|| (defendIcon && !defendIcon->isDisabled())
			|| (holdingIcon && !holdingIcon->isDisabled());
		at = Point(pos.x + pos.w - size - (slotTaken ? size + 1 : 0), pos.y + pos.h - size);
	}
	to.draw(tideBadge, at);
}

const std::shared_ptr<IImage> & StackQueue::tideBadgeImage(size_t tideIndex)
{
	auto & badge = tideBadges.at(tideIndex);
	if(!badge)
		badge = elementalTidePresentation::loadBadge(newHorizonsElementalTides::CYCLE.at(tideIndex));
	return badge;
}

void StackQueue::StackBox::drawFrozenBadge(Canvas & to) const
{
	if(!frozenHelp.empty())
	{
		const Point center(pos.x + 9, pos.y + pos.h - 18);
		const ColorRGBA ice(178, 224, 244, 255);
		to.drawLine(center + Point(0, -8), center + Point(7, 0), ice, ice);
		to.drawLine(center + Point(7, 0), center + Point(0, 8), ice, ice);
		to.drawLine(center + Point(0, 8), center + Point(-7, 0), ice, ice);
		to.drawLine(center + Point(-7, 0), center + Point(0, -8), ice, ice);
		to.drawText(center, FONT_TINY, ice, ETextAlignment::CENTER, "F");
	}

}

void StackQueue::StackBox::show(Canvas & to)
{
	CIntObject::show(to);
	drawTideBadge(to);
	drawFrozenBadge(to);

	if(isBoundUnitHighlighted())
		to.drawBorder(background->pos, Colors::CYAN, 2);
}

void StackQueue::StackBox::hover(bool on)
{
	if(!frozenHelp.empty())
	{
		if(on)
			ENGINE->statusbar()->write(frozenHelp);
		else
			ENGINE->statusbar()->clearIfMatching(frozenHelp);
		return;
	}
	if(extraActivationHelp.empty())
		return;

	if(on)
		ENGINE->statusbar()->write(extraActivationHelp);
	else
		ENGINE->statusbar()->clearIfMatching(extraActivationHelp);
}

BattleHex StackQueue::StackBox::getBoundUnitHex() const
{
	if(!boundUnitID.has_value())
		return BattleHex::INVALID;

	const auto * unit = owner->owner.getBattle()->battleGetUnitByID(*boundUnitID);
	if(!unit || !unit->alive())
		return BattleHex::INVALID;

	return unit->getPosition();
}

void StackQueue::StackBox::clickPressed(const Point & cursorPosition)
{
	// clicking a stack in the queue is equivalent to clicking it on the battlefield
	BattleHex hex = getBoundUnitHex();

	if(hex.isValid())
		owner->owner.actionsController->onHexLeftClicked(hex);
}

void StackQueue::StackBox::showPopupWindow(const Point & cursorPosition)
{
	// right-clicking a stack in the queue is equivalent to right-clicking it on the battlefield
	BattleHex hex = getBoundUnitHex();

	if(hex.isValid())
		owner->owner.actionsController->onHexRightClicked(hex);
}
