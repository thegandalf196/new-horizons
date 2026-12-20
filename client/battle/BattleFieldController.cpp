/*
 * BattleFieldController.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "BattleFieldController.h"
#include "BattleForecastBadgesView.h"
#include "BattleTacticalIndicators.h"

#include "BattleActionsController.h"
#include "BattleEffectsController.h"
#include "BattleInterface.h"
#include "BattleHero.h"
#include "BattleObstacleController.h"
#include "BattleProjectileController.h"
#include "CreatureAnimation.h"
#include "BattleRenderer.h"
#include "BattleTideOrb.h"
#include "BattleSiegeController.h"
#include "BattleStacksController.h"
#include "BattleWindow.h"
#include "NewHorizonsProtectLink.h"
#include "NewHorizonsHoldAnchor.h"
#include "../../lib/battle/NewHorizonsOpportunityAttack.h"
#include "../../lib/battle/BattleMovementQuery.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../adventureMap/CInGameConsole.h"
#include "../gui/CursorHandler.h"
#include "render/CAnimation.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/Colors.h"
#include "render/EFont.h"
#include "render/IImage.h"
#include "../render/IFont.h"
#include "render/IRenderHandler.h"
#include "render/IScreenHandler.h"
#include "../gui/TextAlignment.h"

#include "../../lib/BattleFieldHandler.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/texts/TextOperations.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/Problem.h"
#include "../../lib/spells/CSpell.h"

/// predefined offsets for earthquake screen shake, matching H3 behavior
static const std::array<Point, 17> earthquakeShakeOffsets = {{
	{ 0,  0},
	{ 2,  2},
	{ 4,  1},
	{ 3, -2},
	{ 0, -6},
	{ 2, -2},
	{-1,  3},
	{-5,  4},
	{-8,  6},
	{-5,  4},
	{-8,  6},
	{-4,  2},
	{-1,  1},
	{-3, -3},
	{-5, -7},
	{-7, -5},
	{-2, -3},
}};

BattleFieldController::BattleFieldController(BattleInterface & owner):
	owner(owner)
{
	OBJECT_CONSTRUCTION;

	tideOrb = std::make_shared<BattleTideOrb>(owner);
	//preparing cells and hexes
	cellBorder = ENGINE->renderHandler().loadImage(ImagePath::builtin("CCELLGRD.BMP"), EImageBlitMode::COLORKEY);
	cellShade = ENGINE->renderHandler().loadImage(ImagePath::builtin("CCELLSHD.BMP"), EImageBlitMode::SIMPLE);
	cellUnitMovementHighlight = ENGINE->renderHandler().loadImage(ImagePath::builtin("UnitMovementHighlight.PNG"), EImageBlitMode::COLORKEY);
	cellUnitMaxMovementHighlight = ENGINE->renderHandler().loadImage(ImagePath::builtin("UnitMaxMovementHighlight.PNG"), EImageBlitMode::COLORKEY);

	for(size_t index = 0; index < firingCellImages.size(); ++index)
	{
		const auto mark = static_cast<battleTacticalIndicators::FiringMark>(index + 1);
		auto image = ENGINE->renderHandler().createImage(
			Point(battleTacticalIndicators::FIRING_CELL_WIDTH, battleTacticalIndicators::FIRING_CELL_HEIGHT),
			CanvasScalingPolicy::AUTO);
		auto cell = image->getCanvas();
		cell.drawColor(Rect(0, 0, battleTacticalIndicators::FIRING_CELL_WIDTH, battleTacticalIndicators::FIRING_CELL_HEIGHT),
			ColorRGBA(0, 0, 0, 0));
		cell.applyTransparency(true);
		for(int y = 0; y < battleTacticalIndicators::FIRING_CELL_HEIGHT; ++y)
			for(int x = 0; x < battleTacticalIndicators::FIRING_CELL_WIDTH; ++x)
				if(const auto pixel = battleTacticalIndicators::firingCellPixel(mark, x, y); pixel.a)
					cell.drawColor(Rect(x, y, 1, 1), pixel);
		firingCellImages[index] = std::move(image);
	}
	const auto gateReservationFlames = ENGINE->renderHandler().loadAnimation(AnimationPath::builtin("C07SPF61"), EImageBlitMode::SIMPLE);
	if(gateReservationFlames)
	{
		for(size_t frame = 0; frame < gateReservationFlames->size(); ++frame)
		{
			auto sourceImage = gateReservationFlames->getImage(frame);
			if(!sourceImage)
				continue;

			Canvas source(Point(sourceImage->width(), sourceImage->height()), CanvasScalingPolicy::IGNORE);
			source.draw(sourceImage, Point(0, 0));
			auto scaledImage = ENGINE->renderHandler().createImage(Point(28, 30), CanvasScalingPolicy::AUTO);
			scaledImage->getCanvas().drawScaled(source, Point(0, 0), Point(28, 30));
			demonicGateReservationFlameFrames.push_back(std::move(scaledImage));
		}
	}

	if(!owner.siegeController)
	{
		auto bfieldType = owner.getBattle()->battleGetBattlefieldType();

		if(bfieldType == BattleField::NONE)
			logGlobal->error("Invalid battlefield returned for current battle");
		else
			background = ENGINE->renderHandler().loadImage(bfieldType.getInfo()->graphics, EImageBlitMode::OPAQUE);
	}
	else
	{
		auto backgroundName = owner.siegeController->getBattleBackgroundName();
		background = ENGINE->renderHandler().loadImage(backgroundName, EImageBlitMode::OPAQUE);
	}

	pos.w = background->width();
	pos.h = background->height();

	updateAccessibleHexes();
	addUsedEvents(LCLICK | SHOW_POPUP | MOVE | TIME | GESTURE);
}

void BattleFieldController::startShakeAnimation()
{
	shakeFrameTotal = 17 * std::clamp(static_cast<int>(4.0f - AnimationControls::getAnimationSpeedFactor()), 1, 3);
	shakeFrameCounter = 0;
	shakeOffset = earthquakeShakeOffsets[0];
}

void BattleFieldController::updateShake()
{
	if (shakeFrameCounter >= shakeFrameTotal)
	{
		shakeOffset = Point(0, 0);
		return;
	}

	shakeFrameCounter++;
	if (shakeFrameCounter < shakeFrameTotal)
		shakeOffset = earthquakeShakeOffsets[shakeFrameCounter % earthquakeShakeOffsets.size()];
	else
		shakeOffset = Point(0, 0);
}

void BattleFieldController::activate()
{
	GAME->interface()->cingconsole->pos = this->pos;
	CIntObject::activate();
}

void BattleFieldController::createHeroes()
{
	OBJECT_CONSTRUCTION;

	// create heroes as part of our constructor for correct positioning inside battlefield
	if(owner.attackingHeroInstance)
		owner.attackingHero = std::make_shared<BattleHero>(owner, owner.attackingHeroInstance, false);

	if(owner.defendingHeroInstance)
		owner.defendingHero = std::make_shared<BattleHero>(owner, owner.defendingHeroInstance, true);
}

void BattleFieldController::gesture(bool on, const Point & initialPosition, const Point & finalPosition)
{
	if (!on && pos.isInside(finalPosition))
		clickPressed(finalPosition);
}

void BattleFieldController::gesturePanning(const Point & initialPosition, const Point & currentPosition, const Point & lastUpdateDistance)
{
	Point distance = currentPosition - initialPosition;

	if (distance.length() < settings["battle"]["swipeAttackDistance"].Float())
		hoveredHex = getHexAtPosition(initialPosition);
	else
		hoveredHex = BattleHex::INVALID;

	currentAttackOriginPoint = currentPosition;

	if (pos.isInside(initialPosition))
		owner.actionsController->onHexHovered(getHoveredHex());
}

void BattleFieldController::mouseMoved(const Point & cursorPosition, const Point & lastUpdateDistance)
{
	currentAttackOriginPoint = cursorPosition;
	// The tide orb sits in the sky above every hex: hovering it is never a hex hover.
	const bool overTideOrb = tideOrb->contains(cursorPosition, pos.topLeft());
	if(overTideOrb)
	{
		hoveredHex = BattleHex::INVALID;
		owner.actionsController->onHoverEnded();
	}
	tideOrb->hover(overTideOrb);
	if(overTideOrb)
		return;

	// hex rects of the bottom rows extend under the command panel, so only treat the cursor as hovering a hex
	// when it is actually over the battlefield - otherwise hovering the panel leaks a unit range highlight.
	// This handler is also invoked when the cursor is over the battle queue: in that case keep the cursor and
	// status bar in sync with the queue-hovered stack, so that pointing at the queue is equivalent to pointing
	// at the stack on the battlefield.
	if (pos.isInside(cursorPosition))
	{
		hoveredHex = getHexAtPosition(cursorPosition);
		owner.actionsController->onHexHovered(getHoveredHex());
	}
	else if (const CStack * queueStack = getQueueHoveredStack())
	{
		hoveredHex = BattleHex::INVALID;
		owner.actionsController->onHexHovered(queueStack->getPosition());
	}
	else
	{
		hoveredHex = BattleHex::INVALID;
		owner.actionsController->onHoverEnded();
	}
}

void BattleFieldController::clickPressed(const Point & cursorPosition)
{
	// a click on the battlefield cancels ongoing auto-combat (H3 behavior)
	if(owner.curInt->isAutoFightOn)
	{
		owner.curInt->isAutoFightOn = false;
		return;
	}

	BattleHex selectedHex = getHoveredHex();

	if (selectedHex != BattleHex::INVALID)
		owner.actionsController->onHexLeftClicked(selectedHex);
}

void BattleFieldController::showPopupWindow(const Point & cursorPosition)
{
	if(tideOrb->contains(cursorPosition, pos.topLeft()))
	{
		tideOrb->showPopup();
		return;
	}
	BattleHex selectedHex = getHoveredHex();
	// The Cart prop answers right-clicks only; a unit, a tower or a pending spell takes precedence.
	if(!owner.getBattle()->battleGetUnitByPos(selectedHex, true) && !owner.actionsController->heroSpellcastingModeActive()
		&& !owner.actionsController->creatureSpellcastingModeActive())
		for(const auto & hero : {owner.attackingHero, owner.defendingHero})
			if(hero && hero->showCartPopup(cursorPosition))
				return;

	if (selectedHex != BattleHex::INVALID)
		owner.actionsController->onHexRightClicked(selectedHex);
}

void BattleFieldController::renderBattlefield(Canvas & canvas)
{
	Rect renderPos = pos;
	renderPos.x += shakeOffset.x;
	renderPos.y += shakeOffset.y;
	Canvas clippedCanvas(canvas, renderPos);

	showBackground(clippedCanvas);
	tideOrb->render(clippedCanvas);
	showHoldTheLineAnchors(clippedCanvas);
	showProtectLinks(clippedCanvas);

	BattleRenderer renderer(owner);

	renderer.execute(clippedCanvas);
	showChainLightningPreviewNumbers(clippedCanvas);
	showDemonicGateReservations(clippedCanvas);
	battleForecastBadges::draw(clippedCanvas, owner, ENGINE->getCursorPosition() - renderPos.topLeft());

	owner.projectilesController->render(clippedCanvas);
}

void BattleFieldController::showHoldTheLineAnchors(Canvas & canvas)
{
	const auto battle = owner.getBattle();
	if(!battle)
		return;

	// A narrow inset follows the native hex dimensions; creatures, Protect links
	// and later targeting layers remain above this position marker.
	const ColorRGBA shadow(54, 39, 21, 210);
	const ColorRGBA amber(220, 177, 91, 224);
	const auto outline = [&](BattleHex hex)
	{
		if(!hex.isAvailable())
			return;
		const auto bounds = hexPositionLocal(hex);
		const int inset = 4;
		const std::array<Point, 6> corners = {{
			Point(bounds.x + bounds.w / 2, bounds.y + inset),
			Point(bounds.x + bounds.w - inset, bounds.y + bounds.h / 4),
			Point(bounds.x + bounds.w - inset, bounds.y + 3 * bounds.h / 4),
			Point(bounds.x + bounds.w / 2, bounds.y + bounds.h - inset),
			Point(bounds.x + inset, bounds.y + 3 * bounds.h / 4),
			Point(bounds.x + inset, bounds.y + bounds.h / 4)
		}};
		for(size_t index = 0; index < corners.size(); ++index)
		{
			const auto & from = corners[index];
			const auto & to = corners[(index + 1) % corners.size()];
			canvas.drawLine(from + Point(1, 1), to + Point(1, 1), shadow, shadow);
			canvas.drawLine(from, to, amber, amber);
		}
	};
	for(const auto & anchor : newHorizonsHoldAnchor::activeAnchors(*battle))
	{
		outline(anchor.head);
		outline(anchor.rear);
	}
}

void BattleFieldController::showProtectLinks(Canvas & canvas)
{
	const auto battle = owner.getBattle();
	if(!battle)
		return;

	const auto footprintCenter = [this](BattleHex head, BattleHex rear)
	{
		Point center = hexPositionLocal(head).center();
		if(rear.isAvailable())
			center = (center + hexPositionLocal(rear).center()) / 2;
		return center;
	};

	const auto drawLinkStroke = [&canvas](Point from, Point to)
	{
		const ColorRGBA shadow(54, 39, 21, 210);
		const ColorRGBA amber(220, 177, 91, 224);
		canvas.drawLine(from + Point(1, 1), to + Point(1, 1), shadow, shadow);
		canvas.drawLine(from, to, amber, amber);
	};

	const auto drawLink = [&](const newHorizonsProtectLink::Link & link)
	{
		const Point protectorCenter = footprintCenter(link.protectorHead, link.protectorRear);
		const Point wardCenter = footprintCenter(link.wardHead, link.wardRear);
		const Point direction = wardCenter - protectorCenter;
		const int length = direction.length();
		if(length == 0)
			return;

		drawLinkStroke(protectorCenter, wardCenter);

		constexpr int arrowInset = 8;
		constexpr int arrowLength = 7;
		constexpr int arrowHalfWidth = 4;
		const Point arrowTip(
			wardCenter.x - direction.x * arrowInset / length,
			wardCenter.y - direction.y * arrowInset / length);
		const Point arrowBase(
			arrowTip.x - direction.x * arrowLength / length,
			arrowTip.y - direction.y * arrowLength / length);
		const Point wingOffset(
			-direction.y * arrowHalfWidth / length,
			direction.x * arrowHalfWidth / length);
		drawLinkStroke(arrowBase + wingOffset, arrowTip);
		drawLinkStroke(arrowBase - wingOffset, arrowTip);
	};
	auto proposed = owner.actionsController->getProposedProtectLink(getHoveredHex());
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto link = newHorizonsProtectLink::activeLink(*battle, side);
		if(!link)
			continue;
		drawLink(*link);
		if(proposed && *proposed == *link)
			proposed.reset(); // Same directed footprint pair is already painted.
	}
	if(proposed)
		drawLink(*proposed);
}

void BattleFieldController::showDemonicGateReservations(Canvas & canvas)
{
	const auto accessibility = owner.getBattle()->getAccessibility();
	const size_t frameCount = demonicGateReservationFlameFrames.size();
	const auto frameIndex = frameCount == 0 ? 0
		: static_cast<size_t>(demonicGateAnimationTime * AnimationControls::getObstaclesSpeed()) % frameCount;
	auto flame = frameCount == 0 ? std::shared_ptr<IImage>() : demonicGateReservationFlameFrames[frameIndex];

	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const BattleHex hex(index);
		if(!accessibility.isDemonicGateReserved(hex))
			continue;

		const auto hexRect = hexPositionLocal(hex);
		if(flame)
			canvas.draw(flame, hexRect.center() - Point(flame->width() / 2, flame->height() / 2));
	}
}

void BattleFieldController::showBackground(Canvas & canvas)
{
	if (owner.stacksController->getActiveStack() != nullptr )
		showBackgroundImageWithHexes(canvas);
	else
		showBackgroundImage(canvas);

	showHighlightedHexes(canvas);
}

void BattleFieldController::showBackgroundImage(Canvas & canvas)
{
	canvas.draw(background, Point(0, 0));

	owner.obstacleController->showAbsoluteObstacles(canvas);
	if ( owner.siegeController )
		owner.siegeController->showAbsoluteObstacles(canvas);

	if (settings["battle"]["cellBorders"].Bool())
	{
		for (int i=0; i<GameConstants::BFIELD_SIZE; ++i)
		{
			if ( i % GameConstants::BFIELD_WIDTH == 0)
				continue;
			if ( i % GameConstants::BFIELD_WIDTH == GameConstants::BFIELD_WIDTH - 1)
				continue;

			canvas.draw(cellBorder, hexPositionLocal(i).topLeft());
		}
	}
}

void BattleFieldController::deactivate()
{
	// Released on deactivation rather than in the destructor, which runs after the window is
	// already gone. A window that is merely covered reclaims the layer on the next redraw.
	ENGINE->screenHandler().releaseLayer(GpuRenderLayer::BATTLE);
	CIntObject::deactivate();
}

bool BattleFieldController::usesGpuLayer() const
{
	return ENGINE->screenHandler().isGpuRenderingEnabled();
}

void BattleFieldController::ensureBackgroundCanvas()
{
	const bool useGpu = usesGpuLayer();
	if(backgroundWithHexes && backgroundOnGpu == useGpu)
		return;

	backgroundOnGpu = useGpu;
	const Point size(background->width(), background->height());

	// createOffscreenCanvas already picks a render target or a plain surface depending on the backend
	backgroundWithHexes = std::make_unique<Canvas>(ENGINE->screenHandler().createOffscreenCanvas(size));
}

void BattleFieldController::showBackgroundImageWithHexes(Canvas & canvas)
{
	// a colour scheme change flips usesGpuLayer() without touching backgroundNeedsRebuild
	if(backgroundNeedsRebuild || backgroundOnGpu != usesGpuLayer())
		rebuildBackgroundWithHexes();

	canvas.draw(*backgroundWithHexes, Point(0, 0));
}

void BattleFieldController::redrawBackgroundWithHexes()
{
	// Only marks the background stale - callers are netpack handlers on the network thread,
	// which must not take the GL context away from the rendering thread.
	backgroundNeedsRebuild = true;
	++firingOverlayEpoch;
	reachability.invalidate();
	meleeReachability.invalidate();
	teleportPreviewNeedsRefresh = true;
}

const BattleHexArray & BattleFieldController::getAvailableHexes() const
{
	const auto * activeStack = owner.stacksController->getActiveStack();
	return reachability.get(activeStack, [this, activeStack]
	{
		return battle::availableMovementActionHexes(*owner.getBattle(), *activeStack);
	});
}

void BattleFieldController::rebuildBackgroundWithHexes()
{
	backgroundNeedsRebuild = false;
	ensureBackgroundCanvas();

	const CStack *activeStack = owner.stacksController->getActiveStack();
	const auto & availableHexes = getAvailableHexes();
	updateTacticalIndicators();

	// prepare background graphic with hexes and shaded hexes
	backgroundWithHexes->draw(background, Point(0,0));
	owner.obstacleController->showAbsoluteObstacles(*backgroundWithHexes);
	if(owner.siegeController)
		owner.siegeController->showAbsoluteObstacles(*backgroundWithHexes);

	// show shaded hexes for active's stack valid movement and the hexes that it can attack
	if(activeStack && settings["battle"]["stackRange"].Bool())
	{
		auto occupiableHexes = owner.getBattle()->battleGetOccupiableHexes(availableHexes, activeStack);
		for(si16 hex = 0; hex < GameConstants::BFIELD_SIZE; hex++)
		{
			//shade occupiable and attackable hexes
			if (occupiableHexes.contains(hex) ||
				(owner.getBattle()->battleCanAttackUnitAction(activeStack, owner.getBattle()->battleGetStackByPos(hex, true)) &&
					owner.getBattle()->battleCanAttackHex(getMeleeSourceHexes(), activeStack, hex)) ||
				(owner.getBattle()->battleGetStackByPos(hex, true) &&
					owner.getBattle()->battleCanShootAction(activeStack, hex)))
				showHighlightedHex(*backgroundWithHexes, cellShade, hex, false);
		}
	}

	// draw cell borders
	if(settings["battle"]["cellBorders"].Bool())
	{
		for(int i=0; i<GameConstants::BFIELD_SIZE; ++i)
		{
			if(i % GameConstants::BFIELD_WIDTH == 0)
				continue;
			if(i % GameConstants::BFIELD_WIDTH == GameConstants::BFIELD_WIDTH - 1)
				continue;

			backgroundWithHexes->draw(cellBorder, hexPositionLocal(i).topLeft());
		}
	}
}

void BattleFieldController::showHighlightedHex(Canvas & canvas, std::shared_ptr<IImage> highlight, const BattleHex & hex, bool darkBorder)
{
	Point hexPos = hexPositionLocal(hex).topLeft();

	canvas.draw(highlight, hexPos);
	if(!darkBorder && settings["battle"]["cellBorders"].Bool())
		canvas.draw(cellBorder, hexPos);
}

BattleHexArray BattleFieldController::getHighlightedHexesForActiveStack()
{
	if(!owner.stacksController->getActiveStack())
		return BattleHexArray();

	if(!settings["battle"]["stackRange"].Bool())
		return BattleHexArray();

	auto hoveredHex = getHoveredHex();

	return owner.getBattle()->battleGetAttackedHexes(owner.stacksController->getActiveStack(), hoveredHex);
}

BattleHexArray BattleFieldController::getMovementRangeForHoveredStack()
{
	if (!owner.stacksController->getActiveStack())
		return BattleHexArray();

	if (!settings["battle"]["movementHighlightOnHover"].Bool() && !ENGINE->isKeyboardShiftDown())
		return BattleHexArray();

	auto hoveredStack = getHoveredStack();
	if(hoveredStack == owner.stacksController->getActiveStack()
		&& hoveredStack && hoveredStack->hasMovedThisActivation()
		&& hoveredStack->pursuitMovementRemaining <= 0 && !hoveredStack->dreadCavalryState.pending)
		return {};
	return hoveredStack ? owner.getBattle()->battleGetOccupiableHexes(hoveredStack, true) : BattleHexArray();
}

BattleHexArray BattleFieldController::getHighlightedHexesForSpellRange()
{
	BattleHexArray result;
	auto hoveredHex = getHoveredHex();
	const auto & chainPreview = owner.actionsController->getChainLightningPreview();
	if(chainPreview.active && chainPreview.aimedHex == hoveredHex)
	{
		for(const auto & recipient : chainPreview.recipients)
		{
			if(recipient.position.isValid()
				&& recipient.position.getX() != 0
				&& recipient.position.getX() != GameConstants::BFIELD_WIDTH - 1)
				result.insert(recipient.position);
			if(recipient.occupiedHex.isValid()
				&& recipient.occupiedHex.getX() != 0
				&& recipient.occupiedHex.getX() != GameConstants::BFIELD_WIDTH - 1)
				result.insert(recipient.occupiedHex);
		}
		return result;
	}

	const spells::Caster *caster = nullptr;
	const CSpell *spell = nullptr;

	spells::Mode mode = owner.actionsController->getCurrentCastMode();
	spell = owner.actionsController->getCurrentSpell(hoveredHex);
	caster = owner.actionsController->getCurrentSpellcaster();

	if(caster && spell) //when casting spell
	{
		// Blink uses shared possible-destination geometry rather than the generic
		// spell effect radius. Every highlighted hex is a possible landing, not a
		// player-selected destination or a promise of the random result.
		if(BattleActionsController::isBlinkSpell(spell))
		{
			const auto preview = owner.actionsController->getBlinkDestinationPreview(spell, hoveredHex);
			if(!preview)
				return result;

			for(const auto & destination : preview->legalDestinations)
				result.insert(destination);
			return result;
		}

		if(BattleActionsController::isSummonTrollsSpell(spell))
			return owner.actionsController->getSummonTrollsTargetHexes(spell);

		if(BattleActionsController::isVerdantPrisonSpell(spell))
			return owner.actionsController->getVerdantPrisonTargetHexes(spell, hoveredHex);

		if(BattleActionsController::isForcedRecallSpell(spell))
			return owner.actionsController->getForcedRecallTargetHexes(spell, hoveredHex);

		if(BattleActionsController::isPhantomArmySpell(spell))
			return owner.actionsController->getPhantomArmyTargetHexes(spell, hoveredHex);

		if(BattleActionsController::isTransfigureMatterSpell(spell))
			return owner.actionsController->getTransfigureMatterTargetHexes(spell);

		// printing shaded hex(es)
		spells::BattleCast event(owner.getBattle().get(), caster, mode, spell);
		auto shadedHexes = spell->battleMechanics(&event)->rangeInHexes(hoveredHex);

		for(const BattleHex & shadedHex : shadedHexes)
		{
			if((shadedHex.getX() != 0) && (shadedHex.getX() != GameConstants::BFIELD_WIDTH - 1))
				result.insert(shadedHex);
		}
	}
	return result;
}

BattleHexArray BattleFieldController::getHighlightedHexesForMovementTarget()
{
	const CStack * stack = owner.stacksController->getActiveStack();
	auto hoveredHex = getHoveredHex();

	if(!stack)
		return {};

	const auto & availableHexes = getAvailableHexes();
	auto hoveredStack = owner.getBattle()->battleGetStackByPos(hoveredHex, false);

	bool canReach = owner.getBattle()->battleCanAttackHex(availableHexes, stack, hoveredHex);
	bool canAttack = owner.getBattle()->battleCanAttackHex(getMeleeSourceHexes(), stack, hoveredHex)
		&& owner.getBattle()->battleCanAttackUnitAction(stack, hoveredStack);
	bool adjacentSpellCaster = stack->hasBonusOfType(BonusType::ADJACENT_SPELLCASTER) && stack->canCast();
	bool canCastAdjacentSpell = false;
	if (canReach && adjacentSpellCaster && hoveredStack)
	{
		spells::Mode mode = owner.actionsController->getCurrentCastMode();
		auto * spell = owner.actionsController->getCurrentSpell(hoveredHex);
		auto * caster = owner.actionsController->getCurrentSpellcaster();
		if(caster && spell)
		{
			spells::Target target;
			target.emplace_back(hoveredStack);
			target.emplace_back(hoveredHex);

			spells::BattleCast event(owner.getBattle().get(), caster, mode, spell);
			canCastAdjacentSpell = spell->battleMechanics(&event)->canBeCastAt(target);
		}
	}

	if(canAttack || canCastAdjacentSpell)
	{
		const bool allowLongWeapon = owner.actionsController->currentActionUsesLongWeapon(hoveredHex);
		BattleHex fromHex = owner.getBattle()->fromWhichHexAttack(stack, hoveredHex, selectAttackDirection(hoveredHex, canAttack), allowLongWeapon);
		assert(fromHex.isValid());
		if(stack->doubleWide())
			return {fromHex, stack->occupiedHex(fromHex)};

		return {fromHex};
	}

	auto toHex = owner.getBattle()->toWhichHexMove(availableHexes, stack, hoveredHex);
	if (!toHex.isValid())
		return {};
	
	if (stack->doubleWide())
		return {toHex, stack->occupiedHex(toHex)};
	else
		return {toHex};
}

void BattleFieldController::updateTacticalIndicators()
{
	opportunityThreatHexes.clear();
	const auto * active = owner.stacksController->getActiveStack();
	const auto battle = owner.getBattle();
	if(!active || !active->alive() || !active->getPosition().isAvailable() || battle->battleTacticDist())
		return;

	const bool canMove = active->canMove()
		&& (!active->hasMovedThisActivation() || active->pursuitMovementRemaining > 0 || active->dreadCavalryState.pending)
		&& !newHorizonsOpportunityAttack::moverExempt(*battle, *active, false);
	if(!canMove)
		return;
	const auto threats = battle->battleAliveUnits();
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const BattleHex hex(index);
		if(!hex.isAvailable())
			continue;
		for(const auto * threat : threats)
		{
			if(threat && newHorizonsOpportunityAttack::threatensFrom(*battle, *threat, *active, hex))
			{
				opportunityThreatHexes.insert(hex);
				break;
			}
		}
	}
}

const CStack * BattleFieldController::firingOverlayShooter(BattleHex & origin)
{
	const auto battle = owner.getBattle();
	const auto * active = owner.stacksController->getActiveStack();
	// A hovered shooter other than the active unit shows its own threat from where it stands.
	if(const auto * hovered = getHoveredStack(); hovered && hovered != active && hovered->isShooter())
	{
		origin = hovered->getPosition();
		return hovered->alive() && hovered->canShoot() ? hovered : nullptr;
	}
	if(!active || !active->alive() || !active->isShooter() || !active->canShoot()
		|| active->pursuitMovementRemaining > 0 || active->dreadCavalryState.pending)
		return nullptr;
	origin = active->getPosition();
	// Over a legal move destination, preview the shot from there: a move keeps the shot open.
	const auto hovered = getHoveredHex();
	const auto & actions = owner.actionsController->getPossibleActions();
	if(hovered.isAvailable() && !battle->battleGetUnitByPos(hovered, true)
		&& std::ranges::any_of(actions, [](const PossiblePlayerBattleAction & action)
		{
			return action.get() == PossiblePlayerBattleAction::MOVE_STACK;
		}))
	{
		const auto destination = battle->toWhichHexMove(getAvailableHexes(), active, hovered);
		if(destination.isAvailable())
			origin = destination;
	}
	return active;
}

void BattleFieldController::updateFiringOverlay()
{
	BattleHex origin;
	const auto * shooter = firingOverlayShooter(origin);
	if(!shooter || !origin.isAvailable())
	{
		firingOverlay.valid = false;
		return;
	}
	const auto battle = owner.getBattle();
	const auto units = battle->battleAliveUnits();
	// Units moving, dying or changing count invalidate the marks even without a background refresh.
	uint64_t signature = firingOverlayEpoch * 1000003ULL + battle->battleGetRound();
	for(const auto * unit : units)
		signature = signature * 1099511628211ULL ^ (static_cast<uint64_t>(unit->unitId()) << 32
			^ static_cast<uint64_t>(unit->getPosition().toInt()) << 16 ^ static_cast<uint64_t>(unit->getCount()));
	if(firingOverlay.valid && firingOverlay.shooter == shooter->unitId() && firingOverlay.origin == origin
		&& firingOverlay.signature == signature)
		return;

	firingOverlay.valid = true;
	firingOverlay.shooter = shooter->unitId();
	firingOverlay.origin = origin;
	firingOverlay.signature = signature;
	const auto accessibility = battle->getAccessibility();
	const int range = shooter->getShootingRangeDistance();
	const auto shooterHexes = shooter->getHexes(origin);
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const BattleHex hex(index);
		auto & mark = firingOverlay.marks[index];
		mark = battleTacticalIndicators::FiringMark::NONE;
		if(!hex.isAvailable() || shooterHexes.contains(hex))
			continue;
		const auto * unit = battle->battleGetUnitByPos(hex, true);
		if(unit && unit->unitId() == shooter->unitId())
			unit = nullptr; // a hex the shooter would leave
		const bool standable = unit || accessibility[index] == EAccessibility::ACCESSIBLE
			|| (accessibility[index] == EAccessibility::ALIVE_STACK && !unit);
		mark = battleTacticalIndicators::firingMark(standable, unit && unit->unitSide() == shooter->unitSide(),
			unit != nullptr, BattleHex::getDistance(origin, hex) <= range,
			[&]() { return battle->battleRangedShotPreview(*shooter, origin, hex); });
	}
}

void BattleFieldController::showFiringOverlay(Canvas & canvas)
{
	updateFiringOverlay();
	if(!firingOverlay.valid)
		return;
	for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
	{
		const auto mark = firingOverlay.marks[index];
		if(mark == battleTacticalIndicators::FiringMark::NONE)
			continue;
		const auto & image = firingCellImages[static_cast<size_t>(mark) - 1];
		if(image)
			canvas.draw(image, hexPositionLocal(BattleHex(index)).topLeft());
	}
}

void BattleFieldController::showHexOutline(Canvas & canvas, const BattleHexArray & region, BattleHex hex, const ColorRGBA & color, bool dashed)
{
	const auto bounds = hexPositionLocal(hex);
	const int width = bounds.w - 1;
	const int height = bounds.h - 1;
	const int inset = dashed ? 5 : 2;
	const std::array<Point, 6> corners{{
		{width / 2, inset}, {width - inset, height / 4},
		{width - inset, height * 3 / 4}, {width / 2, height - inset},
		{inset, height * 3 / 4}, {inset, height / 4}
	}};
	for(size_t edge = 0; edge < corners.size(); ++edge)
	{
		if(!battleTacticalIndicators::boundaryEdge(region, hex, edge))
			continue;
		const Point from = bounds.topLeft() + corners[edge];
		const Point to = bounds.topLeft() + corners[(edge + 1) % corners.size()];
		const Point delta = to - from;
		const ColorRGBA backing(28, 20, 12, 220);
		// Two coloured pixels over a dark one keep the contour readable on bright terrain.
		const Point step = std::abs(delta.x) < std::abs(delta.y) ? Point(1, 0) : Point(0, 1);
		const auto stroke = [&](const Point & start, const Point & end)
		{
			canvas.drawLine(start + step * 2, end + step * 2, backing, backing);
			canvas.drawLine(start + step, end + step, color, color);
			canvas.drawLine(start, end, color, color);
		};
		if(dashed)
		{
			for(int part : {0, 2})
				stroke(from + Point(delta.x * part / 3, delta.y * part / 3),
					from + Point(delta.x * (part + 1) / 3, delta.y * (part + 1) / 3));
		}
		else
		{
			stroke(from, to);
		}
	}
}

void BattleFieldController::showTacticalIndicators(Canvas & canvas)
{
	if(!owner.stacksController->getActiveStack())
		return;
	const auto visible = battleTacticalIndicators::overlayVisibility(battleTacticalIndicators::showOrdinaryIndicators(
		owner.actionsController->heroSpellcastingModeActive(),
		owner.actionsController->creatureSpellcastingModeActive(),
		owner.actionsController->heroOrderTargetingModeActive(), owner.getBattle()->battleTacticDist() != 0),
		settings["battle"]["rangeLimitHighlightOnHover"].Bool(), settings["battle"]["opportunityAttackOutlines"].Bool());
	if(visible.firing)
		showFiringOverlay(canvas);
	if(!visible.opportunity)
		return;
	for(const auto hex : opportunityThreatHexes)
		showHexOutline(canvas, opportunityThreatHexes, hex, ColorRGBA(224, 72, 48, 240), true);
}

void BattleFieldController::showHighlightedHexes(Canvas & canvas)
{
	// A selected Teleport unit exposes every legal destination even while the
	// pointer is outside the field. Do not rebuild prediction on mouse motion.
	if(showTeleportDestinationHexes(canvas))
		return;
	if(owner.actionsController->skirmisherActionModeActive())
	{
		const auto & targets = owner.actionsController->getSkirmisherLegalTargetHexes();
		const auto & firingHexes = owner.actionsController->getSkirmisherLegalFiringHexes();
		for(const auto & hex : targets) showHighlightedHex(canvas, cellShade, hex, true);
		for(const auto & hex : firingHexes) showHighlightedHex(canvas, cellShade, hex, true);
		const auto hovered = getHoveredHex();
		if(hovered.isValid() && (vstd::contains(targets, hovered) || vstd::contains(firingHexes, hovered)))
			showHighlightedHex(canvas, cellUnitMovementHighlight, hovered, false);
		return;
	}
	if(owner.actionsController->repeatedPlacementModeActive())
	{
		for(const auto & hex : owner.actionsController->getRepeatedPlacementLegalHexes())
			showHighlightedHex(canvas, cellShade, hex, true);
		const auto hoveredHex = getHoveredHex();
		if(hoveredHex.isValid() && owner.actionsController->repeatedPlacementHexIsLegal(hoveredHex)
			&& !owner.actionsController->repeatedPlacementHexIsSelected(hoveredHex))
			showHighlightedHex(canvas, cellShade, hoveredHex, false);
		for(const auto & hex : owner.actionsController->getRepeatedPlacementSelectedHexes())
			showHighlightedHex(canvas, cellUnitMovementHighlight, hex, false);
		return;
	}
	// Storm of Daggers selects ordered enemy stack IDs on the battlefield. Keep
	// selected stacks marked while the pointer moves and highlight only new,
	// live enemy targets; final full-vector legality is checked on Confirm.
	if(owner.actionsController->stormOfDaggersTargetSelectionModeActive())
	{
		const auto battle = owner.getBattle();
		for(const auto unitId : owner.actionsController->stormOfDaggersSelectedTargetIds())
		{
			const auto * selected = battle ? battle->battleGetUnitByID(unitId) : nullptr;
			if(!selected)
				continue;
			showHighlightedHex(canvas, cellUnitMovementHighlight, selected->getPosition(), false);
			if(selected->doubleWide())
				showHighlightedHex(canvas, cellUnitMovementHighlight, selected->occupiedHex(), false);
		}

		const auto hovered = getHoveredHex();
		if(hovered.isValid() && owner.actionsController->stormOfDaggersTargetHexIsLegal(hovered))
			showHighlightedHex(canvas, cellUnitMovementHighlight, hovered, false);
		return;
	}
	// Soul Chain has one designated primary and optional ordered secondaries.
	// Keep all selected stacks marked while the cursor previews only new enemy IDs.
	if(owner.actionsController->soulChainTargetSelectionModeActive())
	{
		const auto battle = owner.getBattle();
		for(const auto unitId : owner.actionsController->soulChainSelectedTargetIds())
		{
			const auto * selected = battle ? battle->battleGetUnitByID(unitId) : nullptr;
			if(!selected)
				continue;
			showHighlightedHex(canvas, cellUnitMovementHighlight, selected->getPosition(), false);
			if(selected->doubleWide())
				showHighlightedHex(canvas, cellUnitMovementHighlight, selected->occupiedHex(), false);
		}

		const auto hovered = getHoveredHex();
		if(hovered.isValid() && owner.actionsController->soulChainTargetHexIsLegal(hovered))
			showHighlightedHex(canvas, cellUnitMovementHighlight, hovered, false);
		return;
	}

	// Canonical New Horizons Fire Wall uses a two-click start/orientation
	// selector.  Show legal starts first, then legal adjacent endpoints once a
	// start has been chosen; the selected start remains visible throughout.
	if(owner.actionsController->fireWallPlacementModeActive())
	{
		if(!owner.actionsController->fireWallPlacementStartSelected())
		{
			for(const auto & hex : owner.actionsController->getFireWallPlacementLegalStartHexes())
				showHighlightedHex(canvas, cellShade, hex, true);
		}
		else
		{
			showHighlightedHex(canvas, cellUnitMovementHighlight,
				owner.actionsController->fireWallPlacementStart(), false);
			for(const auto & hex : owner.actionsController->getFireWallPlacementLegalEndpoints())
				showHighlightedHex(canvas, cellShade, hex, true);
		}
		return;
	}

	// Vengeful Vines marks the ordered selections and the legal hovered next
	// location. The third valid location is submitted immediately by the
	// controller; occupied and obstructed playable hexes remain selectable.
	if(owner.actionsController->vengefulVinesTargetSelectionModeActive())
	{
		const auto & selected = owner.actionsController->getVengefulVinesSelectedHexes();
		for(const auto & hex : selected)
			showHighlightedHex(canvas, cellUnitMovementHighlight, hex, false);

		const auto hovered = getHoveredHex();
		if(hovered.isValid() && owner.actionsController->vengefulVinesHexIsLegalCandidate(hovered))
			showHighlightedHex(canvas, cellShade, hovered, true);
		return;
	}

	// Targeted Orders use the same battlefield as creature actions.  Their
	// candidates are presentation-only highlights; the callback is queried
	// again on click and remains authoritative for the submitted unit IDs.
	if(owner.actionsController->heroOrderTargetingModeActive())
	{
		for(const auto & hex : owner.actionsController->getHeroOrderTargetingLegalHexes())
			showHighlightedHex(canvas, cellShade, hex, true);
		for(const auto & hex : owner.actionsController->getHeroOrderTargetingSelectedHexes())
			showHighlightedHex(canvas, cellUnitMovementHighlight, hex, false);
		const auto hovered = getHoveredHex();
		if(hovered.isValid() && owner.actionsController->heroOrderTargetingHexIsLegal(hovered))
			showHighlightedHex(canvas, cellUnitMovementHighlight, hovered, false);
		return;
	}

	if(const auto [tentCandidates, tentEmphasis] = owner.actionsController->getTentTargetingHighlights(getHoveredHex());
		!tentCandidates.empty() || !tentEmphasis.empty())
	{
		for(const auto & hex : tentCandidates) showHighlightedHex(canvas, cellShade, hex, true);
		for(const auto & hex : tentEmphasis) showHighlightedHex(canvas, cellUnitMovementHighlight, hex, false);
		return;
	}

	showTacticalIndicators(canvas);

	BattleHexArray hoveredStackMovementRangeHexes = getMovementRangeForHoveredStack();
	BattleHexArray hoveredSpellHexes = getHighlightedHexesForSpellRange();
	BattleHexArray hoveredMoveHexes  = getHighlightedHexesForMovementTarget();

	BattleHex hoveredHex = getHoveredHex();
	BattleHexArray hoveredMouseHex = hoveredHex.isAvailable() ? BattleHexArray({ hoveredHex }) : BattleHexArray();

	const CStack * hoveredStack = getHoveredStack();
	if(!hoveredStack && hoveredHex == BattleHex::INVALID)
		return;

	bool useSpellRangeForMouse = hoveredHex != BattleHex::INVALID
		&& (owner.actionsController->currentActionSpellcasting(getHoveredHex())
			|| owner.actionsController->creatureSpellcastingModeActive()); //at least shooting with SPELL_LIKE_ATTACK can operate in spellcasting mode without being actual spellcast
	bool useMoveRangeForMouse = !hoveredMoveHexes.empty() || !settings["battle"]["mouseShadow"].Bool();


	BattleHexArray hoveredMouseHexes;
	if(hoveredHex != BattleHex::INVALID && owner.actionsController->currentActionWalkAndCast(getHoveredHex()))
	{
		hoveredMouseHexes = hoveredSpellHexes;
		for(const auto & hex : useMoveRangeForMouse ? hoveredMoveHexes : hoveredMouseHex)
		{
			hoveredMouseHexes.insert(hex);
		}
	}
	else
	{
		hoveredMouseHexes = useSpellRangeForMouse
			? hoveredSpellHexes
			: ( useMoveRangeForMouse ? hoveredMoveHexes : hoveredMouseHex);
	}

	for(int hex = 0; hex < GameConstants::BFIELD_SIZE; ++hex)
	{
		bool stackMovement = hoveredStackMovementRangeHexes.contains(hex);
		bool mouse = hoveredMouseHexes.contains(hex);

		if(stackMovement && mouse) // area where hovered stackMovement can move shown with highlight. Because also affected by mouse cursor, shade as well
		{
			showHighlightedHex(canvas, cellUnitMovementHighlight, hex, false);
			showHighlightedHex(canvas, cellShade, hex, true);
		}
		if(!stackMovement && mouse) // hexes affected only at mouse cursor shown as shaded
		{
			showHighlightedHex(canvas, cellShade, hex, true);
		}
		if(stackMovement && !mouse) // hexes where hovered stackMovement can move shown with highlight
		{
			showHighlightedHex(canvas, cellUnitMovementHighlight, hex, false);
		}
	}
}

bool BattleFieldController::showTeleportDestinationHexes(Canvas & canvas)
{
	const auto * spell = owner.actionsController->getTeleportSelectedSpell();
	const auto * selected = owner.actionsController->getTeleportSelectedStack(spell);
	const auto casterIdentity = owner.actionsController->getTeleportPreviewCasterIdentity();
	const auto battle = owner.getBattle();
	if(!selected || !casterIdentity || !battle || !battle->getBattle())
	{
		teleportDestinationHexes.clear();
		teleportPreviewStack = nullptr;
		teleportPreviewNeedsRefresh = true;
		return false;
	}
	const auto session = owner.actionsController->getCastingSession();
	const auto treeVersion = selected->getTreeVersion();
	const auto round = battle->battleGetRound();
	if(teleportPreviewNeedsRefresh || teleportPreviewStack != selected
		|| teleportPreviewSpell != spell || teleportPreviewCaster != casterIdentity->caster
		|| teleportPreviewController != casterIdentity->actionController.getNum()
		|| teleportPreviewCasterTreeVersion != casterIdentity->treeVersion
		|| teleportPreviewBattle != battle->getBattle() || teleportPreviewSession != session
		|| teleportPreviewTreeVersion != treeVersion || teleportPreviewRound != round)
	{
		teleportDestinationHexes = owner.actionsController->getTeleportDestinationHexes(spell);
		const auto afterPrediction = owner.actionsController->getTeleportPreviewCasterIdentity();
		if(!afterPrediction)
		{
			teleportDestinationHexes.clear();
			teleportPreviewNeedsRefresh = true;
			return false;
		}
		teleportPreviewStack = selected;
		teleportPreviewSpell = spell;
		teleportPreviewCaster = afterPrediction->caster;
		teleportPreviewController = afterPrediction->actionController.getNum();
		teleportPreviewCasterTreeVersion = afterPrediction->treeVersion;
		teleportPreviewBattle = battle->getBattle();
		teleportPreviewSession = session;
		teleportPreviewTreeVersion = selected->getTreeVersion();
		teleportPreviewRound = round;
		teleportPreviewNeedsRefresh = false;
	}
	for(const auto & hex : teleportDestinationHexes)
		showHighlightedHex(canvas, cellShade, hex, true);
	return true;
}

Rect BattleFieldController::hexPositionLocal(const BattleHex & hex) const
{
	int x = 14 + ((hex.getY())%2==0 ? 22 : 0) + 44*hex.getX();
	int y = 86 + 42 *hex.getY();
	int w = cellShade->width();
	int h = cellShade->height();
	return Rect(x, y, w, h);
}

Rect BattleFieldController::hexPositionAbsolute(const BattleHex & hex) const
{
	return hexPositionLocal(hex) + pos.topLeft();
}

bool BattleFieldController::isPixelInHex(Point const & position)
{
	return !cellShade->isTransparent(position);
}

BattleHex BattleFieldController::getHoveredHex()
{
	// if mouse is not over the battlefield itself but over a stack in the battle queue,
	// treat the position of that stack as the hovered hex so that pointing at the queue
	// is equivalent to pointing at the stack on the battlefield
	if(hoveredHex == BattleHex::INVALID)
	{
		if(const CStack * queueStack = getQueueHoveredStack())
			return queueStack->getPosition();
	}

	return hoveredHex;
}

const CStack* BattleFieldController::getQueueHoveredStack() const
{
	if(!owner.windowObject->getQueueHoveredUnitId().has_value())
		return nullptr;

	for(const CStack * stack : owner.getBattle()->battleGetAllStacks())
		if(stack->unitId() == *owner.windowObject->getQueueHoveredUnitId())
			return stack;

	return nullptr;
}

const CStack* BattleFieldController::getHoveredStack()
{
	const CStack* hoveredStack = owner.getBattle()->battleGetStackByPos(hoveredHex, true);

	if(const CStack * queueStack = getQueueHoveredStack())
		hoveredStack = queueStack;

	return hoveredStack;
}

BattleHex BattleFieldController::getHexAtPosition(Point hoverPos)
{
	if (owner.attackingHero)
	{
		if (owner.attackingHero->pos.isInside(hoverPos))
			return BattleHex::HERO_ATTACKER;
	}

	if (owner.defendingHero)
	{
		if (owner.defendingHero->pos.isInside(hoverPos))
			return BattleHex::HERO_DEFENDER;
	}

	for (int h = 0; h < GameConstants::BFIELD_SIZE; ++h)
	{
		Rect hexPosition = hexPositionAbsolute(h);

		if (!hexPosition.isInside(hoverPos))
			continue;

		if (isPixelInHex(hoverPos - hexPosition.topLeft()))
			return h;
	}

	return BattleHex::INVALID;
}

void BattleFieldController::updateAccessibleHexes()
{
	auto accessibility = owner.getBattle()->getAccessibility();

	for(int i = 0; i < accessibility.size(); i++)
		stackCountOutsideHexes[i] = (accessibility[i] == EAccessibility::ACCESSIBLE || (accessibility[i] == EAccessibility::SIDE_COLUMN));
}

bool BattleFieldController::stackCountOutsideHex(const BattleHex & number) const
{
	return stackCountOutsideHexes[number.toInt()];
}

void BattleFieldController::showAll(Canvas & to)
{
	show(to);
}

void BattleFieldController::tick(uint32_t msPassed)
{
	demonicGateAnimationTime += msPassed / 1000.f;
	updateShake();
	tideOrb->tick(msPassed);
	updateAccessibleHexes();
	owner.stacksController->tick(msPassed);
	owner.obstacleController->tick(msPassed);
	owner.projectilesController->tick(msPassed);
	owner.effectsController->tick(msPassed);
}

void BattleFieldController::show(Canvas & to)
{
	if(usesGpuLayer())
	{
		// the battlefield is composited from its own GPU layer, so the software screen only
		// has to stop covering it. Safe from any thread - it only writes into the surface.
		to.drawColor(pos, ColorRGBA(0, 0, 0, 0));

		// a redraw arriving from another thread is queued by CIntObject::redraw() and reaches us
		// from the next frame instead, so by here the GL context is ours
		assert(ENGINE->amIGuiThread());

		Canvas layer = ENGINE->screenHandler().getLayerCanvas(GpuRenderLayer::BATTLE);
		renderBattlefield(layer);

		if (isActive() && isGesturing() && getHoveredHex() != BattleHex::INVALID)
			layer.draw(ENGINE->cursor().getCurrentImage(), hexPositionAbsolute(getHoveredHex()).center() - ENGINE->cursor().getPivotOffset());

		return;
	}

	CanvasClipRectGuard guard(to, pos);

	renderBattlefield(to);

	if (isActive() && isGesturing() && getHoveredHex() != BattleHex::INVALID)
		to.draw(ENGINE->cursor().getCurrentImage(), hexPositionAbsolute(getHoveredHex()).center() - ENGINE->cursor().getPivotOffset());
}

bool BattleFieldController::receiveEvent(const Point & position, int eventType) const
{
	if (eventType == HOVER)
		return true;
	return CIntObject::receiveEvent(position, eventType);
}
