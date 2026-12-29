/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AssetGenerator.h"

#include "../GameEngine.h"
#include "CAnimation.h"
#include "IRenderHandler.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"

#include <array>
#include <cmath>
#include <numbers>

namespace
{
constexpr int volleyFrames = 16;
constexpr int volleySize = 160;
constexpr double arrowFlightFrames = 11;

struct Arrow
{
	int x; ///< start, from the middle of the picture
	int y;
	double start; ///< the frame in which it leaves
};

constexpr std::array volleyArrows = {
	Arrow{-26, 20, 0}, Arrow{-8, 28, 0.7}, Arrow{10, 22, 1.5}, Arrow{-18, 38, 2.2},
	Arrow{2, 42, 3}, Arrow{-34, 34, 3.6}, Arrow{16, 36, 4.2}};

ImagePath volleyFrame(int frame)
{
	return ImagePath::builtin("NH_order_volley_" + std::to_string(frame) + ".png");
}
}

void AssetGenerator::registerVolleyEffect()
{
	AnimationLayoutMap right;
	AnimationLayoutMap left;
	for(int frame = 0; frame < volleyFrames; ++frame)
	{
		imageFiles[volleyFrame(frame)] = [this, frame](){ return createVolleyFrame(frame); };
		ImageLocator locator(volleyFrame(frame), EImageBlitMode::SIMPLE);
		right[0].push_back(locator);
		locator.verticalFlip = true; // Swaps left and right: the army on the right shoots to the left.
		left[0].push_back(locator);
	}
	animationFiles[AnimationPath::builtin("SPRITES/NH_order_volley")] = right;
	animationFiles[AnimationPath::builtin("SPRITES/NH_order_volley_mirrored")] = left;
}

AssetGenerator::CanvasPtr AssetGenerator::createVolleyFrame(int frame) const
{
	auto result = ENGINE->renderHandler().createImage(Point(volleySize, volleySize), CanvasScalingPolicy::IGNORE);
	auto canvas = result->getCanvas();
	// The elves' arrow: nine pictures, from straight up over level to straight down.
	const auto arrowPictures = ENGINE->renderHandler().loadAnimation(AnimationPath::builtin("PELFX"), EImageBlitMode::SIMPLE);
	const int last = static_cast<int>(arrowPictures->size(0)) - 1;
	if(last < 1)
		return result;

	for(const auto & arrow : volleyArrows)
	{
		const double time = (frame - arrow.start) / arrowFlightFrames;
		if(time <= 0 || time > 1.05)
			continue;
		const double x = volleySize / 2 + arrow.x + 95 * time;
		const double y = volleySize / 2 + arrow.y - 165 * time + 75 * time * time;
		if(y < 0 || y >= volleySize - 10 || x >= volleySize - 10)
			continue;
		const double angle = std::atan2(165 - 150 * time, 95.0) * 180 / std::numbers::pi;
		const int picture = std::clamp(static_cast<int>(std::lround((90 - angle) * last / 180)), 0, last);
		const auto image = arrowPictures->getImage(picture, 0);
		if(!image)
			continue;
		const Rect content = image->contentRect();
		const Point corner(std::clamp(static_cast<int>(x) - content.w / 2, 0, volleySize - content.w),
			std::clamp(static_cast<int>(y) - content.h / 2, 0, volleySize - content.h));
		canvas.draw(image, corner, content);
	}
	return result;
}
