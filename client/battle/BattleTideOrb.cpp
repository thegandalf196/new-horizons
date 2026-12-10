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
constexpr uint32_t TIDE_ORB_GLOW_MS = 3200;
constexpr int TIDE_ORB_FIELD_CENTRE_X = 400;
constexpr int TIDE_ORB_TOP = 8;
constexpr int TIDE_ORB_COMPACT_SIZE = 32;
constexpr std::array<std::pair<int, int>, 3> TIDE_ORB_GLOW_LAYERS{{{5, 14}, {3, 22}, {1, 32}}};

double swirlAngularSpeed(newHorizonsElementalTides::Tide tide)
{
	using Tide = newHorizonsElementalTides::Tide;
	switch(tide)
	{
	case Tide::FIRE:  return -1.35; // matches the painted flame vortex direction
	case Tide::AIR:   return  1.65;
	case Tide::WATER: return -1.15;
	case Tide::EARTH: return  0.65;
	}
	return 1.0;
}

ColorRGBA swirlColor(newHorizonsElementalTides::Tide tide, double along, uint8_t alpha)
{
	using Tide = newHorizonsElementalTides::Tide;
	switch(tide)
	{
	case Tide::FIRE:
		return ColorRGBA(255, static_cast<uint8_t>(235 - 125 * along), static_cast<uint8_t>(120 - 100 * along), alpha);
	case Tide::AIR:
		return ColorRGBA(static_cast<uint8_t>(235 - 35 * along), static_cast<uint8_t>(248 - 18 * along), 255, alpha);
	case Tide::WATER:
		return ColorRGBA(static_cast<uint8_t>(185 - 85 * along), static_cast<uint8_t>(245 - 45 * along), 255, alpha);
	case Tide::EARTH:
		return ColorRGBA(static_cast<uint8_t>(235 - 55 * along), static_cast<uint8_t>(205 - 65 * along), static_cast<uint8_t>(125 - 60 * along), alpha);
	}
	return ColorRGBA(255, 255, 255, alpha);
}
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
	if(shown)
		ambientMs += msPassed;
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

void BattleTideOrb::drawGlow(Canvas & canvas, Tide tide, double intensity) const
{
	const auto area = localRect();
	const auto centre = area.center();
	const int baseRadius = area.w / 2;
	auto glow = elementalTidePresentation::style(tide).color;
	for(const auto & [expand, baseAlpha] : TIDE_ORB_GLOW_LAYERS)
	{
		const int r = baseRadius + expand;
		glow.a = static_cast<uint8_t>(std::clamp(baseAlpha * intensity, 0.0, 255.0));
		if(glow.a == 0)
			continue;
		for(int dy = -r; dy <= r; ++dy)
		{
			const int half = static_cast<int>(std::sqrt(std::max(0, r * r - dy * dy)));
			if(half > 0)
				canvas.drawColorBlended(Rect(centre.x - half, centre.y + dy, half * 2 + 1, 1), glow);
		}
	}
}

void BattleTideOrb::drawSwirlMotion(Canvas & canvas, Tide tide, double alphaScale) const
{
	const auto area = localRect();
	const auto centre = area.center();
	const double radius = area.w * 0.5;
	const double t = static_cast<double>(ambientMs) / 1000.0;
	const double speed = swirlAngularSpeed(tide);
	const double dir = speed >= 0.0 ? 1.0 : -1.0;
	const double hoverBoost = hovered ? 1.3 : 1.0;

	// Three continuous luminous spiral streams circulating strictly inside the fixed orb.
	constexpr int arms = 3;
	constexpr int steps = 28;
	for(int arm = 0; arm < arms; ++arm)
	{
		const double armBase = t * speed + arm * (2.0 * std::numbers::pi / arms);
		for(int s = 0; s < steps; ++s)
		{
			const double along = static_cast<double>(s) / (steps - 1);
			const double r = radius * (0.08 + 0.68 * along);
			const double angle = armBase + dir * along * 2.5;
			const double x = centre.x + std::cos(angle) * r;
			const double y = centre.y + std::sin(angle) * r;
			const double envelope = std::sin(along * std::numbers::pi);
			const double shimmer = 0.72 + 0.28 * std::sin(t * 3.0 - along * 5.0 + arm * 2.1);
			const uint8_t alpha = static_cast<uint8_t>(std::clamp(92.0 * envelope * shimmer * alphaScale * hoverBoost, 0.0, 155.0));
			if(alpha < 8)
				continue;
			const int sz = along > 0.18 && along < 0.72 ? 2 : 1;
			canvas.drawColorBlended(
				Rect(static_cast<int>(std::lround(x)) - sz / 2, static_cast<int>(std::lround(y)) - sz / 2, sz, sz),
				swirlColor(tide, along, alpha));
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
	const double ambientPulse = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * (ambientMs % TIDE_ORB_GLOW_MS) / TIDE_ORB_GLOW_MS);
	double glowIntensity = (0.30 + 0.20 * ambientPulse) * blend;
	if(hovered)
	{
		const double pulse = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * hoverMs / TIDE_ORB_PULSE_MS);
		alpha = static_cast<uint8_t>(alpha * (0.94 + 0.06 * pulse));
		glowIntensity = (0.65 + 0.55 * pulse) * blend;
	}
	drawGlow(canvas, *shown, glowIntensity);
	drawOrb(canvas, *shown, alpha);
	drawSwirlMotion(canvas, *shown, blend);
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
