/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleTideOrb.h"
#include "BattleInterface.h"
#include "BattleWindow.h"
#include "ElementalTidePresentation.h"
#include "../GameEngine.h"
#include "../windows/InfoWindows.h"
#include "render/Canvas.h"
#include "render/IImage.h"
#include "../../lib/battle/CPlayerBattleCallback.h"

#include <numbers>

namespace
{
constexpr uint32_t TIDE_ORB_FADE_MS = 600;
constexpr uint32_t TIDE_ORB_PULSE_MS = 1400;
constexpr int TIDE_ORB_FIELD_CENTRE_X = 400;
constexpr int TIDE_ORB_TOP = 8;
constexpr int TIDE_ORB_COMPACT_SIZE = 32;
constexpr std::array<std::pair<int, int>, 3> TIDE_ORB_GLOW_LAYERS{{{5, 14}, {3, 22}, {1, 32}}};
}

BattleTideOrb::BattleTideOrb(BattleInterface & owner)
	: owner(owner)
{
	const auto battle = owner.getBattle();
	// Heroes and their Skills cannot change during a combat: decide once.
	active = battle && newHorizonsElementalTides::battleHasTides(*battle);
}

BattleTideOrb::~BattleTideOrb()
{
	if(hovered && !statusText.empty())
		ENGINE->statusbar()->clearIfMatching(statusText);
}

std::optional<BattleTideOrb::Tide> BattleTideOrb::currentTide() const
{
	const auto battle = owner.getBattle();
	if(!active || !battle)
		return std::nullopt;
	return newHorizonsElementalTides::tideForRound(battle->battleGetRound());
}

Rect BattleTideOrb::localRect() const
{
	const int queueHeight = owner.windowObject ? owner.windowObject->embeddedQueueHeight() : 0;
	// Below an embedded queue the sky is shallower: shrink the orb so it
	// still ends above the first hex row.
	const int size = queueHeight > 0 ? TIDE_ORB_COMPACT_SIZE : elementalTidePresentation::orbSize();
	const int top = queueHeight > 0 ? queueHeight + 2 : TIDE_ORB_TOP;
	return Rect(TIDE_ORB_FIELD_CENTRE_X - size / 2, top, size, size);
}

BattleTideOrb::OrbImage & BattleTideOrb::imageFor(Tide tide)
{
	auto & slot = images[static_cast<size_t>(tide)];
	const int size = localRect().w;
	if(!slot.image || (slot.authored && slot.image->dimensions() != Point(size, size)))
	{
		slot.image = elementalTidePresentation::loadOrb(tide, slot.authored);
		if(slot.image && slot.authored && slot.image->dimensions() != Point(size, size))
			slot.image->scaleTo(Point(size, size), EScalingAlgorithm::BILINEAR);
	}
	return slot;
}

void BattleTideOrb::tick(uint32_t msPassed)
{
	const auto tide = currentTide();
	if(tide != shown)
	{
		fading = shown;
		shown = tide;
		fadeMs = 0;
		refreshStatus();
	}
	if(fading)
	{
		fadeMs += msPassed;
		if(fadeMs >= TIDE_ORB_FADE_MS)
			fading.reset();
	}
	if(hovered)
		hoverMs += msPassed;
}

void BattleTideOrb::drawOrb(Canvas & canvas, Tide tide, uint8_t alpha)
{
	auto & orb = imageFor(tide);
	if(!orb.image)
		return;
	const auto area = localRect();
	const auto size = orb.image->dimensions();
	const Point topLeft = area.center() - Point(size.x / 2, size.y / 2);
	orb.image->setAlpha(alpha);
	canvas.draw(orb.image, topLeft);
	orb.image->setAlpha(255);
	// The stock school icon is square: frame it in the tide's colour.
	if(!orb.authored)
	{
		auto color = elementalTidePresentation::style(tide).color;
		color.a = alpha;
		canvas.drawBorder(Rect(topLeft - Point(1, 1), size + Point(2, 2)), color, 1);
	}
}

void BattleTideOrb::drawHoverGlow(Canvas & canvas, Tide tide) const
{
	const auto area = localRect();
	const auto centre = area.center();
	const double pulse = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * hoverMs / TIDE_ORB_PULSE_MS);
	const int baseRadius = area.w / 2;
	auto glow = elementalTidePresentation::style(tide).color;
	for(const auto & [expand, baseAlpha] : TIDE_ORB_GLOW_LAYERS)
	{
		const int r = baseRadius + expand;
		glow.a = static_cast<uint8_t>(baseAlpha * (0.65 + 0.55 * pulse));
		for(int dy = -r; dy <= r; ++dy)
		{
			const int half = static_cast<int>(std::sqrt(std::max(0, r * r - dy * dy)));
			if(half > 0)
				canvas.drawColorBlended(Rect(centre.x - half, centre.y + dy, half * 2 + 1, 1), glow);
		}
	}
}

void BattleTideOrb::render(Canvas & canvas)
{
	if(!shown)
		return;
	const double blend = fading ? std::min(1.0, static_cast<double>(fadeMs) / TIDE_ORB_FADE_MS) : 1.0;
	if(fading)
		drawOrb(canvas, *fading, static_cast<uint8_t>(255 * (1.0 - blend)));
	uint8_t alpha = static_cast<uint8_t>(255 * blend);
	if(hovered)
	{
		const double pulse = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * hoverMs / TIDE_ORB_PULSE_MS);
		alpha = static_cast<uint8_t>(alpha * (0.92 + 0.08 * pulse));
		drawHoverGlow(canvas, *shown);
	}
	drawOrb(canvas, *shown, alpha);
}

bool BattleTideOrb::contains(const Point & cursor, const Point & fieldOrigin) const
{
	return shown && (localRect() + fieldOrigin).isInside(cursor);
}

void BattleTideOrb::refreshStatus()
{
	if(!hovered)
		return;
	if(!statusText.empty())
		ENGINE->statusbar()->clearIfMatching(statusText);
	statusText = shown ? elementalTidePresentation::statusLine(*shown) : std::string();
	if(!statusText.empty())
		ENGINE->statusbar()->write(statusText);
}

void BattleTideOrb::hover(bool on)
{
	if(on == hovered)
	{
		if(on && !statusText.empty())
			ENGINE->statusbar()->write(statusText);
		return;
	}
	if(!on)
	{
		if(!statusText.empty())
			ENGINE->statusbar()->clearIfMatching(statusText);
		statusText.clear();
		hovered = false;
		hoverMs = 0;
		return;
	}
	hovered = true;
	refreshStatus();
}

void BattleTideOrb::showPopup() const
{
	const auto battle = owner.getBattle();
	if(shown && battle)
		CRClickPopup::createAndPush(elementalTidePresentation::popupText(*battle, *shown));
}
