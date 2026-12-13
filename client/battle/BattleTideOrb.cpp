/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleTideOrb.h"
#include "BattleInterface.h"
#include "BattleWindow.h"
#include "CreatureAnimation.h"
#include "ElementalTidePresentation.h"
#include "../GameEngine.h"
#include "../windows/InfoWindows.h"
#include "render/Canvas.h"
#include "render/IImage.h"
#include "../../lib/battle/CPlayerBattleCallback.h"

#include <numbers>

namespace
{
constexpr uint32_t TIDE_ORB_PULSE_MS = 1400;
constexpr uint32_t TIDE_ORB_GLOW_MS = 3200;
constexpr int TIDE_ORB_FIELD_CENTRE_X = 400;
constexpr int TIDE_ORB_TOP = 8;
constexpr int TIDE_ORB_COMPACT_SIZE = 32;
constexpr double TIDE_ORB_HOVER_SWIRL_RATE = 1.6;
constexpr double TIDE_ORB_MATERIALISE_GLOW = 2.4;
constexpr std::array<std::pair<int, int>, 3> TIDE_ORB_GLOW_LAYERS{{{5, 14}, {3, 22}, {1, 32}}};

/// Entrance and hand-over follow the battle animation speed, but stay readable at
/// either end of the setting: 1 (slow) .. 2 (default) .. 3 and faster.
double tideOrbTransitionRate()
{
	return std::clamp(std::sqrt(AnimationControls::getAnimationSpeedFactor() / 2.0), 0.75, 2.0);
}
}

BattleTideOrb::BattleTideOrb(BattleInterface & owner)
	: owner(owner)
	, timeline(elementalTidePresentation::swirlLayout())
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

BattleTideOrb::OrbArt & BattleTideOrb::artFor(Tide tide)
{
	auto & slot = art[static_cast<size_t>(tide)];
	const int size = localRect().w;
	if(slot.size == size)
		return slot;
	// Loaded on first use and again only when an embedded queue changes the orb's size.
	const int native = elementalTidePresentation::orbSize();
	slot.size = size;
	slot.swirl = elementalTidePresentation::loadOrbSwirl(tide);
	slot.still = elementalTidePresentation::loadOrb(tide, slot.authored);
	if(slot.swirl && size != native)
		slot.swirl->scaleTo(slot.swirl->dimensions() * size / native, EScalingAlgorithm::BILINEAR);
	if(slot.still && slot.authored && slot.still->dimensions() != Point(size, size))
		slot.still->scaleTo(Point(size, size), EScalingAlgorithm::BILINEAR);
	return slot;
}

void BattleTideOrb::tick(uint32_t msPassed)
{
	const auto tide = currentTide();
	timeline.advance(tide ? std::optional<int>(static_cast<int>(*tide)) : std::nullopt, msPassed, tideOrbTransitionRate(),
		hovered ? TIDE_ORB_HOVER_SWIRL_RATE : 1.0);
	const auto presented = timeline.presented();
	const auto nowShown = presented ? std::optional<Tide>(static_cast<Tide>(*presented)) : std::nullopt;
	if(nowShown != shown)
	{
		shown = nowShown;
		refreshStatus();
	}
	if(shown)
		ambientMs += msPassed;
	if(hovered)
		hoverMs += msPassed;
}

void BattleTideOrb::drawOrb(Canvas & canvas, const TideOrbTimeline::View & view, double alphaScale)
{
	const auto tide = static_cast<Tide>(view.element);
	auto & orb = artFor(tide);
	const auto area = localRect();
	const auto alpha = static_cast<uint8_t>(std::clamp(255.0 * view.alpha * alphaScale, 0.0, 255.0));
	if(orb.swirl)
	{
		const Rect frame(view.frame * area.w, view.entranceRow ? area.h : 0, area.w, area.h);
		orb.swirl->setAlpha(alpha);
		canvas.draw(orb.swirl, area.topLeft(), frame);
		orb.swirl->setAlpha(255);
		return;
	}
	if(!orb.still)
		return;
	const auto size = orb.still->dimensions();
	const Point topLeft = area.center() - Point(size.x / 2, size.y / 2);
	orb.still->setAlpha(alpha);
	canvas.draw(orb.still, topLeft);
	orb.still->setAlpha(255);
	// The stock school icon is square: frame it in the tide's colour.
	if(!orb.authored)
	{
		auto color = elementalTidePresentation::style(tide).color;
		color.a = alpha;
		canvas.drawBorder(Rect(topLeft - Point(1, 1), size + Point(2, 2)), color, 1);
	}
}

void BattleTideOrb::drawGlow(Canvas & canvas, Tide tide, double intensity, double radiusScale) const
{
	const auto area = localRect();
	const auto centre = area.center();
	const int baseRadius = static_cast<int>(std::lround(area.w / 2 * radiusScale));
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

void BattleTideOrb::render(Canvas & canvas)
{
	timeline.onRender();
	if(const auto leaving = timeline.leavingView())
		drawOrb(canvas, *leaving, 1.0);
	const auto view = timeline.shownView();
	if(!view)
		return;
	const auto tide = static_cast<Tide>(view->element);
	const double ambientPulse = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * (ambientMs % TIDE_ORB_GLOW_MS) / TIDE_ORB_GLOW_MS);
	double glowIntensity = 0.30 + 0.20 * ambientPulse;
	double alphaScale = 1.0;
	if(hovered)
	{
		const double pulse = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * hoverMs / TIDE_ORB_PULSE_MS);
		alphaScale = 0.94 + 0.06 * pulse;
		glowIntensity = 0.65 + 0.55 * pulse;
	}
	// Materialising: the glow grows with the orb and flares once in the tide's colour.
	glowIntensity = glowIntensity * view->alpha + TIDE_ORB_MATERIALISE_GLOW * view->pulse;
	drawGlow(canvas, tide, glowIntensity, view->scale);
	drawOrb(canvas, *view, alphaScale);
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
