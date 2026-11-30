/*
 * Faction First Aid Tent resources, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "StdInc.h"
#include "AssetGenerator.h"
#include "../GameEngine.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "IRenderHandler.h"
#include "CDefFile.h"
#include "../../lib/filesystem/Filesystem.h"
#include <array>
#include <utility>

namespace
{
constexpr std::array<const char *, 9> TENT_FACTIONS{
	"castle", "rampart", "tower", "inferno", "necropolis", "dungeon", "stronghold", "fortress", "conflux"};

// Holding, hit, defend and death groups of the original First Aid Tent animation.
constexpr std::array<std::pair<int, int>, 4> TENT_GROUP_FRAMES{{{2, 6}, {3, 9}, {4, 9}, {5, 6}}};

// The First Aid Tent is creature 147; its portrait frames follow the two-frame portrait header.
constexpr int TENT_ARTIFACT_FRAME = 6;
constexpr int TENT_PORTRAIT_FRAME = 149;
}

void AssetGenerator::registerSupportTentAssets()
{
	// The faction Tent resources are composed from the player's installed original
	// First Aid Tent, so no original-derived pixels ship with New Horizons.
	for(const auto * faction : TENT_FACTIONS)
	{
		const std::string base = std::string("nh/support-review/faction-tents/") + faction;
		imageFiles[ImagePath::builtin(base + "/icons/inventory-44.png")] = [this]()
		{
			return createOriginalDefFrameImage(AnimationPath::builtin("ARTIFACT"), 0, TENT_ARTIFACT_FRAME);
		};
		imageFiles[ImagePath::builtin(base + "/icons/small-32.png")] = [this]()
		{
			return createOriginalDefFrameImage(AnimationPath::builtin("CPRSMALL"), 0, TENT_PORTRAIT_FRAME);
		};
		imageFiles[ImagePath::builtin(base + "/icons/portrait-58x64.png")] = [this]()
		{
			return createOriginalDefFrameImage(AnimationPath::builtin("TWCRPORT"), 0, TENT_PORTRAIT_FRAME);
		};

		AnimationLayoutMap layout;
		for(const auto & [group, frames] : TENT_GROUP_FRAMES)
			for(int frame = 0; frame < frames; ++frame)
				layout[group].emplace_back(AnimationPath::builtin("SMTENT"), frame, group, EImageBlitMode::COLORKEY);
		// Generated layouts are looked up under the SPRITES/ prefix, like every original animation.
		animationFiles[AnimationPath::builtin("SPRITES/" + base)] = std::move(layout);
	}
}

AssetGenerator::CanvasPtr AssetGenerator::createOriginalDefFrameImage(const AnimationPath & animation, int group, int frame) const
{
	const AnimationPath originalDef = animation.addPrefix("SPRITES/");
	if(group < 0 || frame < 0 || !CResourceHandler::get()->existsResource(originalDef))
		return nullptr;
	const CDefFile definition(originalDef);
	if(!definition.hasFrame(frame, group))
		return nullptr;

	ImageLocator locator(animation, frame, group, EImageBlitMode::COLORKEY);
	locator.originalDefFrame = true;
	locator.scalingFactor = 1;
	const auto original = ENGINE->renderHandler().loadImage(locator);
	if(!original || original->dimensions().x <= 0 || original->dimensions().y <= 0)
		return nullptr;

	const Point size = original->dimensions();
	auto result = ENGINE->renderHandler().createImage(size, CanvasScalingPolicy::IGNORE);
	Canvas canvas = result->getCanvas();
	canvas.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
	canvas.draw(original, Point(0, 0));
	return result;
}
