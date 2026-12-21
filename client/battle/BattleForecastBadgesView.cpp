/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleForecastBadgesView.h"
#include "BattleActionsController.h"
#include "BattleFieldController.h"
#include "BattleForecastBadges.h"
#include "BattleInterface.h"
#include "BattleSpellHitPreview.h"
#include "BattleStacksController.h"
#include "../GameEngine.h"
#include "render/Canvas.h"
#include "render/Colors.h"
#include "render/EFont.h"
#include "render/IFont.h"
#include "render/IRenderHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/PossiblePlayerBattleAction.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/effects/Effect.h"

namespace
{
const ColorRGBA forecastBadgeFill(26, 16, 10, 235);
const ColorRGBA forecastBadgeEdge(232, 140, 40, 255);
const ColorRGBA forecastBadgeDigits(244, 44, 34, 255);
constexpr int forecastBadgeHeight = 14;
/// The health and shield bars sit up to this far above a count box.
constexpr int forecastCountBarsHeight = 8;
/// Where the two cursor badges stand around the attack cursor's hot spot:
/// the kills up and to the right, the attacker's losses down and to the left.
const Point forecastKillsOffset(22, -16);
const Point forecastLossesOffset(-12, 20);

Rect forecastBadgeBounds(const Point & centre, const std::string & text)
{
	const int width = std::max(forecastBadgeHeight + 1, static_cast<int>(text.size()) * 6 + 8);
	return Rect(centre.x - width / 2, centre.y - forecastBadgeHeight / 2, width, forecastBadgeHeight);
}

void drawForecastBadge(Canvas & canvas, const Rect & bounds, const std::string & text)
{
	canvas.drawColor(bounds, forecastBadgeFill);
	canvas.drawBorder(bounds, forecastBadgeEdge);
	const auto centre = bounds.center();
	const auto dash = text.find('-');
	if(dash == std::string::npos)
	{
		canvas.drawText(centre, EFonts::FONT_TINY, forecastBadgeDigits, ETextAlignment::CENTER, text);
		return;
	}
	// The tiny font has no dash glyph: draw the range's dash as a short line.
	const auto font = ENGINE->renderHandler().loadFont(EFonts::FONT_TINY);
	const auto low = text.substr(0, dash);
	const auto high = text.substr(dash + 1);
	const int lowWidth = static_cast<int>(font->getStringWidth(low));
	const int highWidth = static_cast<int>(font->getStringWidth(high));
	canvas.drawText(Point(centre.x - 3 - lowWidth / 2, centre.y), EFonts::FONT_TINY, forecastBadgeDigits, ETextAlignment::CENTER, low);
	canvas.drawColor(Rect(centre.x - 2, centre.y, 4, 1), forecastBadgeDigits);
	canvas.drawText(Point(centre.x + 3 + highWidth / 2, centre.y), EFonts::FONT_TINY, forecastBadgeDigits, ETextAlignment::CENTER, high);
}

/// A cursor badge never covers the target's count box: it moves above the box and its bars.
Rect forecastBadgeClearOf(Rect bounds, const std::optional<Rect> & countBox)
{
	if(countBox && bounds.intersectionTest(*countBox))
		bounds.y = countBox->y - forecastCountBarsHeight - bounds.h;
	return bounds;
}
}

void battleForecastBadges::draw(Canvas & canvas, BattleInterface & owner, const Point & cursor)
{
	const auto * active = owner.stacksController->getActiveStack();
	const auto & state = owner.actionsController->getForecastBadges();
	if(!active || !state.current(owner.fieldController->getHoveredHex().toInt(), active->unitId()))
		return;
	const auto battle = owner.getBattle();
	const auto countBoxOf = [&](uint32_t unitId) -> std::optional<Rect>
	{
		const auto * stack = battle->battleGetStackByID(unitId);
		return stack ? std::optional<Rect>(owner.stacksController->stackAmountBoxArea(stack)) : std::nullopt;
	};
	const auto targetBox = countBoxOf(state.attackTarget);
	for(const auto & [badge, offset] : {std::pair{&state.attack.kills, forecastKillsOffset},
		std::pair{&state.attack.losses, forecastLossesOffset}})
		if(*badge)
			drawForecastBadge(canvas, forecastBadgeClearOf(forecastBadgeBounds(cursor + offset, **badge), targetBox), **badge);
	for(const auto & [unitId, text] : state.stacks)
		if(const auto box = countBoxOf(unitId))
			drawForecastBadge(canvas, forecastBadgeBounds(Point(box->center().x,
				box->y - forecastCountBarsHeight - forecastBadgeHeight / 2), text), text);
}

void BattleActionsController::refreshSpellForecastBadges(PossiblePlayerBattleAction action, const BattleHex & hoveredHex)
{
	const auto kind = action.get();
	if(kind != PossiblePlayerBattleAction::AIMED_SPELL_CREATURE && kind != PossiblePlayerBattleAction::ANY_LOCATION
		&& kind != PossiblePlayerBattleAction::WALK_AND_SPELLCAST)
		return;
	// Chain Lightning's hops carry the numbers its status line prints.
	const auto & chain = getChainLightningPreview();
	if(chain.active && chain.aimedHex == hoveredHex)
	{
		for(const auto & recipient : chain.recipients)
			if(const auto badge = battleForecastBadges::spellHit(-recipient.projectedDamage, -recipient.estimatedKills))
				forecastBadges.stacks.emplace_back(recipient.unitId, *badge);
		return;
	}
	const CSpell * spell = kind == PossiblePlayerBattleAction::WALK_AND_SPELLCAST
		? getStackSpellToCast(hoveredHex) : action.spell().toSpell();
	if(!spell || !spell->isDamage())
		return;
	const auto battle = owner.getBattle();
	const auto * caster = getCurrentSpellcaster();
	const auto mode = getCurrentCastMode();
	// Mirror Scales: the status bar names the stack the spell is turned onto instead.
	const auto * target = getStackForHex(hoveredHex);
	if(target && battleSpellHitPreview::mirrorScalesReceiver(*battle, *spell, caster, mode, *target))
		return;
	for(const auto & [unitId, value] : battleSpellHitPreview::effectsByStack(*battle, *spell, caster, mode, hoveredHex))
		if(const auto badge = battleForecastBadges::spellHit(value.hpDelta, value.unitsDelta))
			forecastBadges.stacks.emplace_back(unitId, *badge);
}

void BattleFieldController::showChainLightningPreviewNumbers(Canvas & canvas)
{
	const auto & preview = owner.actionsController->getChainLightningPreview();
	if(!preview.active)
		return;

	for(const auto & recipient : preview.recipients)
	{
		if(!recipient.position.isValid())
			continue;

		const auto hexRect = hexPositionLocal(recipient.position);
		const auto text = std::to_string(recipient.hopNumber);
		const int badgeWidth = std::max(15, static_cast<int>(text.size()) * 6 + 6);
		const Rect badge(hexRect.x + 2, hexRect.y + hexRect.h - 15, badgeWidth, 13);
		canvas.drawColor(badge, ColorRGBA(32, 20, 12, 245));
		canvas.drawBorder(badge, ColorRGBA(220, 184, 105, 255));
		canvas.drawText(badge.center(), EFonts::FONT_TINY, Colors::YELLOW, ETextAlignment::CENTER, text);
	}
}
