/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleCartEffectsPresentation.h"
#include "BattleAnimationClasses.h"
#include "BattleEffectsController.h"
#include "BattleFieldController.h"
#include "BattleInterface.h"
#include "BattleRenderer.h"
#include "BattleStacksController.h"
#include "CreatureAnimation.h"
#include "render/Canvas.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

namespace battleCartEffectsPresentation
{
namespace
{
constexpr uint32_t PUSH_SLIDE_DURATION_MS = 180;
constexpr uint32_t BURN_PULSE_PERIOD_MS = 1100;

class PushSlideAnimation final : public BattleAnimation
{
	const CStack * stack;
	Point startPos;
	Point endPos;
	uint32_t elapsed = 0;

public:
	PushSlideAnimation(BattleInterface & owner, const CStack * stack, BattleHex destHex)
		: BattleAnimation(owner), stack(stack)
	{
		const auto anim = stackAnimation(stack);
		startPos = anim ? anim->pos.topLeft() : Point();
		endPos = owner.stacksController->getStackPositionAtHex(destHex, stack);
	}

	bool init() override
	{
		if(!stack || !stackAnimation(stack))
		{
			delete this;
			return false;
		}
		return true;
	}

	void tick(uint32_t msPassed) override
	{
		elapsed += msPassed;
		const double t = std::min(1.0, static_cast<double>(elapsed) / PUSH_SLIDE_DURATION_MS);
		const double eased = 1.0 - (1.0 - t) * (1.0 - t);
		const int x = startPos.x + static_cast<int>(std::lround((endPos.x - startPos.x) * eased));
		const int y = startPos.y + static_cast<int>(std::lround((endPos.y - startPos.y) * eased));
		if(const auto anim = stackAnimation(stack))
			anim->pos.moveTo(Point(x, y));
		if(elapsed >= PUSH_SLIDE_DURATION_MS)
			delete this;
	}
};

void drawBurningHexGlow(Canvas & canvas, const Rect & hexRect, double pulse)
{
	const Point center(hexRect.x + hexRect.w / 2, hexRect.y + hexRect.h / 2 + 4);
	const int outerRx = std::max(8, hexRect.w / 2 - 3);
	const int outerRy = std::max(6, hexRect.h / 3);
	const ColorRGBA outer(235, 72, 16, static_cast<uint8_t>(45 + 35 * pulse));
	const ColorRGBA inner(255, 176, 48, static_cast<uint8_t>(60 + 45 * pulse));
	for(int dy = -outerRy; dy <= outerRy; ++dy)
	{
		const double ratio = static_cast<double>(dy) / outerRy;
		const int half = static_cast<int>(outerRx * std::sqrt(std::max(0.0, 1.0 - ratio * ratio)));
		if(half > 0)
			canvas.drawColorBlended(Rect(center.x - half, center.y + dy, half * 2 + 1, 1), outer);
	}
	const int innerRx = outerRx * 2 / 3;
	const int innerRy = outerRy * 2 / 3;
	for(int dy = -innerRy; dy <= innerRy; ++dy)
	{
		const double ratio = static_cast<double>(dy) / std::max(1, innerRy);
		const int half = static_cast<int>(innerRx * std::sqrt(std::max(0.0, 1.0 - ratio * ratio)));
		if(half > 0)
			canvas.drawColorBlended(Rect(center.x - half, center.y + dy, half * 2 + 1, 1), inner);
	}
}
}

void BurningHexPresentation::collect(BattleInterface & owner, BattleRenderer & renderer) const
{
	const auto battle = owner.getBattle();
	if(!battle || !owner.fieldController)
		return;
	std::set<BattleHex> burning;
	for(const auto * stack : battle->battleGetAllStacks(false))
	{
		if(!stack || !stack->alive() || stack->isGhost())
			continue;
		const BattleHex hex = stack->burningIgnitionHex();
		if(hex.isAvailable())
			burning.insert(hex);
	}
	if(burning.empty())
		return;
	const double pulse = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * elapsedMs / BURN_PULSE_PERIOD_MS);
	for(const BattleHex hex : burning)
	{
		const Rect hexRect = owner.fieldController->hexPositionLocal(hex);
		renderer.insert(EBattleFieldLayer::EFFECTS, hex, [hexRect, pulse](BattleRenderer::RendererRef canvas)
		{
			drawBurningHexGlow(canvas, hexRect, pulse);
		});
	}
}

void stackPushed(BattleInterface & owner, const CStack * stack, const BattleHexArray & destHex)
{
	if(!stack || destHex.empty())
		return;
	owner.checkForAnimations();
	const BattleHex destination = destHex.back();
	owner.addToAnimationStage(EAnimationEvents::MOVEMENT, [&owner, stack, destination]()
	{
		owner.stacksController->addNewAnim(new PushSlideAnimation(owner, stack, destination));
	});
	owner.executeStagedAnimations();
	owner.waitForAnimations();
}

void gazeStrike(BattleInterface & owner, BattleHex dest)
{
	if(dest.isAvailable() && owner.effectsController)
		owner.effectsController->displayEffect(EBattleEffect::MAGIC_MIRROR, dest);
}
}
