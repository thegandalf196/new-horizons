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
#include "../lobby/LobbyOptionsLayout.h"
#include "../lobby/LobbyScreenLayout.h"
#include "CAnimation.h"
#include "IRenderHandler.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"

void AssetGenerator::registerLobbyAssets()
{
	imageFiles[ImagePath::builtin("newHorizonsCardMapStep.png")] = [this](){ return createScenarioCardBoxes(scenarioCardLayout::MAP_STEP_STRIPS); };
	imageFiles[ImagePath::builtin("newHorizonsCardMatch.png")] = [this](){ return createScenarioCardBoxes(scenarioCardLayout::MATCH_STRIPS); };
	imageFiles[ImagePath::builtin("newHorizonsCardSummary.png")] = [this](){ return createScenarioCardBoxes(scenarioCardLayout::SUMMARY_STRIPS); };
	imageFiles[ImagePath::builtin("newHorizonsCardConditions.png")] = [this](){ return createScenarioCardBoxes(scenarioCardLayout::LOWER_STRIPS); };
	imageFiles[ImagePath::builtin("newHorizonsMapFacts.png")] = [this](){ return createScenarioCardBoxes(scenarioCardLayout::MAP_FACTS_STRIPS); };
	imageFiles[ImagePath::builtin("newHorizonsPlayersBackground.png")] = [this](){ return createPlayersBackground(); };
	imageFiles[ImagePath::builtin("newHorizonsDifficultyCard.png")] = [this](){ return createScenarioCardBoxes(difficultyCardLayout::STRIPS); };
	animationFiles[AnimationPath::builtin("SPRITES/NH_lobbyOptionsTab")] = createWidenedLobbyButton("GSPBUT2", "NH_lobbyOptionsTab", lobbyOptionsLayout::TAB_WIDTH);
	animationFiles[AnimationPath::builtin("SPRITES/NH_lobbyFullWidth")] = createWidenedLobbyButton("GSPBUTT", "NH_lobbyFullWidth", lobbyScreenLayout::FULL_WIDTH);
}

/// The player table without the original turn duration under it.
AssetGenerator::CanvasPtr AssetGenerator::createPlayersBackground() const
{
	const auto original = ENGINE->renderHandler().loadImage(ImageLocator(ImagePath::builtin("ADVOPTBK"), EImageBlitMode::OPAQUE));
	auto image = ENGINE->renderHandler().createImage(original->dimensions(), CanvasScalingPolicy::IGNORE);
	Canvas canvas = image->getCanvas();
	canvas.draw(original, Point(0, 0));
	canvas.draw(original, Point(53, 567), Rect(53, 520, 339, 3));
	canvas.draw(original, Point(53, 520), Rect(53, 264, 339, 47));
	return image;
}

/// An original option button made wider: its middle is repeated between its two ends.
AssetGenerator::AnimationLayoutMap AssetGenerator::createWidenedLobbyButton(const std::string & source, const std::string & name, int width)
{
	constexpr int LEFT_END = 24; // the arrow of the button belongs to it
	constexpr int RIGHT_END = 6;
	const auto original = ENGINE->renderHandler().loadAnimation(AnimationPath::builtin(source), EImageBlitMode::OPAQUE);

	AnimationLayoutMap layout;
	for(int frame = 0; frame < 4; ++frame)
	{
		const ImagePath file = ImagePath::builtin(name + std::to_string(frame) + ".png");
		imageFiles[file] = [original, frame, width]()
		{
			const auto button = original->getImage(frame);
			const Point size = button->dimensions();
			const int middle = size.x - LEFT_END - RIGHT_END;
			auto image = ENGINE->renderHandler().createImage(Point(width, size.y), CanvasScalingPolicy::IGNORE);
			Canvas canvas = image->getCanvas();
			canvas.draw(button, Point(0, 0), Rect(0, 0, LEFT_END, size.y));
			for(int x = LEFT_END; x < width - RIGHT_END; x += middle)
				canvas.draw(button, Point(x, 0), Rect(LEFT_END, 0, std::min(middle, width - RIGHT_END - x), size.y));
			canvas.draw(button, Point(width - RIGHT_END, 0), Rect(size.x - RIGHT_END, 0, RIGHT_END, size.y));
			return image;
		};
		layout[0].push_back(ImageLocator(file, EImageBlitMode::SIMPLE));
	}
	return layout;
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
