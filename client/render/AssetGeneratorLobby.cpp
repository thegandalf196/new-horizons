/*
 * AssetGeneratorLobby.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "AssetGenerator.h"

#include "../GameEngine.h"
#include "../lobby/DifficultyCardLayout.h"
#include "CAnimation.h"
#include "IRenderHandler.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"

void AssetGenerator::registerLobbyAssets()
{
	imageFiles[ImagePath::builtin("newHorizonsScenarioCard.png")] = [this](){ return createScenarioCardBoxes(scenarioCardLayout::STRIPS); };
	imageFiles[ImagePath::builtin("newHorizonsDifficultyCard.png")] = [this](){ return createScenarioCardBoxes(difficultyCardLayout::STRIPS); };
	animationFiles[AnimationPath::builtin("SPRITES/NH_startingResourcesStep")] = createStartingResourcesStep();
}

/// Boxes made from full-width strips of the original scenario card, one below the other.
AssetGenerator::CanvasPtr AssetGenerator::createScenarioCardBoxes(std::span<const scenarioCardLayout::Strip> strips) const
{
	using namespace scenarioCardLayout;
	const auto original = ENGINE->renderHandler().loadImage(ImageLocator(ImagePath::builtin("GSELPOP1"), EImageBlitMode::OPAQUE));
	auto image = ENGINE->renderHandler().createImage(Point(WIDTH, stripsHeight(strips)), CanvasScalingPolicy::IGNORE);
	Canvas canvas = image->getCanvas();
	int top = 0;
	for(const auto & strip : strips)
	{
		canvas.draw(original, Point(0, top), Rect(LEFT, strip.source, WIDTH, strip.height));
		top += strip.height;
	}
	return image;
}

/// The wide option button of the same screen, shortened between its two ends.
AssetGenerator::AnimationLayoutMap AssetGenerator::createStartingResourcesStep()
{
	using namespace difficultyCardLayout;
	const auto original = ENGINE->renderHandler().loadAnimation(AnimationPath::builtin("GSPBUT2"), EImageBlitMode::OPAQUE);

	AnimationLayoutMap layout;
	for(int frame = 0; frame < 4; ++frame)
	{
		const ImagePath name = ImagePath::builtin("NH_startingResourcesStep" + std::to_string(frame) + ".png");
		imageFiles[name] = [original, frame]()
		{
			const auto source = original->getImage(frame);
			auto image = ENGINE->renderHandler().createImage(Point(STEP_WIDTH, STEP_HEIGHT), CanvasScalingPolicy::IGNORE);
			Canvas canvas = image->getCanvas();
			canvas.draw(source, Point(0, 0), Rect(0, 0, STEP_WIDTH - STEP_EDGE, STEP_HEIGHT));
			canvas.draw(source, Point(STEP_WIDTH - STEP_EDGE, 0),
				Rect(source->dimensions().x - STEP_EDGE, 0, STEP_EDGE, STEP_HEIGHT));
			return image;
		};
		layout[0].push_back(ImageLocator(name, EImageBlitMode::SIMPLE));
	}
	return layout;
}
