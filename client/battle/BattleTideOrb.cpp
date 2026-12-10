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
constexpr uint32_t TIDE_ORB_BOB_MS = 3800;
constexpr uint32_t TIDE_ORB_GLOW_MS = 3200;
constexpr int TIDE_ORB_FIELD_CENTRE_X = 400;
constexpr int TIDE_ORB_TOP = 8;
constexpr int TIDE_ORB_COMPACT_SIZE = 32;
constexpr std::array<std::pair<int, int>, 3> TIDE_ORB_GLOW_LAYERS{{{5, 14}, {3, 22}, {1, 32}}};

ColorRGBA moteColor(newHorizonsElementalTides::Tide tide, double life, uint8_t alpha)
{
	using Tide = newHorizonsElementalTides::Tide;
	switch(tide)
	{
	case Tide::FIRE:
		// Warm golden-yellow core cooling toward deep ember orange as it rises.
		return ColorRGBA(255, static_cast<uint8_t>(220 - 115 * life), static_cast<uint8_t>(90 - 70 * life), alpha);
	case Tide::AIR:
		return ColorRGBA(215, 240, 255, alpha);
	case Tide::WATER:
		return ColorRGBA(150, 230, 255, alpha);
	case Tide::EARTH:
		return ColorRGBA(215, 185, 115, alpha);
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

Point BattleTideOrb::bobOffset() const
{
	const double phase = 2.0 * std::numbers::pi * (ambientMs % TIDE_ORB_BOB_MS) / TIDE_ORB_BOB_MS;
	return Point(0, static_cast<int>(std::lround(1.5 * std::sin(phase))));
}

void BattleTideOrb::drawOrb(Canvas & canvas, Tide tide, uint8_t alpha)
{
	auto & orb = imageFor(tide);
	if(!orb.image)
		return;
	const auto area = localRect();
	const auto size = orb.image->dimensions();
	const Point topLeft = area.center() + bobOffset() - Point(size.x / 2, size.y / 2);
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
	const auto centre = area.center() + bobOffset();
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

void BattleTideOrb::drawAmbientMotion(Canvas & canvas, Tide tide, double alphaScale) const
{
	const auto area = localRect();
	const auto centre = area.center() + bobOffset();
	const double radius = area.w * 0.5;
	const double t = static_cast<double>(ambientMs) / 1000.0;
	const double hoverBoost = hovered ? 1.35 : 1.0;
	constexpr int count = 7;

	for(int i = 0; i < count; ++i)
	{
		const double seed = i * 1.61803398875;
		double x = centre.x;
		double y = centre.y;
		double life = 0.5;
		int w = 2;
		int h = 2;

		if(tide == Tide::FIRE)
		{
			const double period = 2.0 + (i % 3) * 0.55;
			life = std::fmod(t / period + seed, 1.0);
			const double spread = (static_cast<double>(i) / (count - 1) - 0.5) * 1.45;
			x = centre.x + spread * radius + std::sin(t * 2.7 + seed * 4.0) * 3.5;
			y = centre.y + radius * 0.65 - life * (radius * 1.85);
			w = life < 0.55 ? 2 : 1;
			h = w;
		}
		else if(tide == Tide::AIR)
		{
			const double speed = 0.85 + (i % 3) * 0.28;
			const double angle = t * speed + seed * 2.0 * std::numbers::pi;
			const double orbit = radius * (0.85 + (i % 2) * 0.25);
			x = centre.x + std::cos(angle) * orbit;
			y = centre.y + std::sin(angle) * (orbit * 0.52) + ((i % 3) - 1) * (radius * 0.22);
			life = 0.5 + 0.5 * std::sin(angle);
			w = 3;
			h = 1;
		}
		else if(tide == Tide::WATER)
		{
			const double period = 2.8 + (i % 3) * 0.6;
			life = std::fmod(t / period + seed, 1.0);
			const double angle = seed * 3.1 + t * 0.65;
			x = centre.x + std::cos(angle) * (radius * (0.45 + 0.55 * life));
			y = centre.y + radius * 0.5 - life * (radius * 1.35) + std::sin(t * 2.0 + seed) * 2.0;
			w = 2;
			h = life < 0.6 ? 2 : 1;
		}
		else
		{
			const double angle = t * (0.42 + (i % 3) * 0.12) + seed * 2.0 * std::numbers::pi;
			const double orbit = radius * (0.78 + (i % 3) * 0.14);
			x = centre.x + std::cos(angle) * orbit;
			y = centre.y + std::sin(angle) * (orbit * 0.72);
			life = 0.5 + 0.5 * std::cos(angle * 2.0 + seed);
			w = 2;
			h = 2;
		}

		const double envelope = std::sin(std::clamp(life, 0.0, 1.0) * std::numbers::pi);
		const uint8_t alpha = static_cast<uint8_t>(std::clamp(135.0 * envelope * alphaScale * hoverBoost, 0.0, 210.0));
		if(alpha < 8)
			continue;
		const ColorRGBA color = moteColor(tide, life, alpha);
		canvas.drawColorBlended(Rect(static_cast<int>(std::lround(x)) - w / 2, static_cast<int>(std::lround(y)) - h / 2, w, h), color);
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
	drawAmbientMotion(canvas, *shown, blend);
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
