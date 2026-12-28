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
#include "IRenderHandler.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"

void AssetGenerator::registerLobbyAssets()
{
	imageFiles[ImagePath::builtin("newHorizonsScenarioCard.png")] = [this](){ return createScenarioCardBoxes(scenarioCardLayout::STRIPS); };
	imageFiles[ImagePath::builtin("newHorizonsDifficultyCard.png")] = [this](){ return createScenarioCardBoxes(difficultyCardLayout::STRIPS); };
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
