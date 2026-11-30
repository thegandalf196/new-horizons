/*
 * Faction First Aid Tent resources, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "StdInc.h"
#include "AssetGenerator.h"
#include "SupportTentArt.h"
#include "../GameEngine.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"
#include "IRenderHandler.h"
#include "CDefFile.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/json/JsonNode.h"
#include <array>
#include <mutex>
#include <utility>

namespace
{
constexpr std::array<const char *, 9> TENT_FACTIONS{
	"castle", "rampart", "tower", "inferno", "necropolis", "dungeon", "stronghold", "fortress", "conflux"};

struct TentGroup
{
	int group;
	int frames;
	const char * state;
};
// Holding, hit, defend and death groups of the original First Aid Tent animation.
constexpr std::array<TentGroup, 4> TENT_GROUPS{{{2, 6, "idle"}, {3, 9, "hit"}, {4, 9, "defend"}, {5, 6, "destroyed"}}};

// The First Aid Tent is creature 147; its portrait frames follow the two-frame portrait header.
constexpr int TENT_ARTIFACT_FRAME = 6;
constexpr int TENT_PORTRAIT_FRAME = 149;
AnimationPath tentAnimation()
{
	return AnimationPath::builtin("SMTENT");
}

std::string framePath(const std::string & base, const TentGroup & group, int frame, const char * suffix = "")
{
	const std::string index = (frame < 10 ? "0" : "") + std::to_string(frame);
	return base + "/" + group.state + "-" + index + suffix + ".png";
}

struct LoadedRecipe
{
	std::optional<supportTentArt::Recipe> recipe;
	std::map<std::string, supportTentArt::FactionRecipe> factions;
};

const LoadedRecipe & tentRecipe()
{
	static std::once_flag once;
	static LoadedRecipe loaded;
	std::call_once(once, []()
	{
		const JsonPath path = JsonPath::builtin("config/newHorizonsSupportTents.json");
		if(!CResourceHandler::get()->existsResource(path))
			return;
		try
		{
			const JsonNode config(path);
			auto recipe = supportTentArt::Recipe::fromJson(config);
			for(const auto * faction : TENT_FACTIONS)
				loaded.factions[faction] = supportTentArt::Recipe::factionFromJson(config["factions"][faction]);
			loaded.recipe = std::move(recipe);
		}
		catch(const std::exception & error)
		{
			logGlobal->error("Faction Tent recipe rejected; plain Tents are used: %s", error.what());
			loaded.factions.clear();
		}
	});
	return loaded;
}

supportTentArt::Pixels readPixels(const std::shared_ptr<IImage> & image)
{
	const Point size = image->dimensions();
	supportTentArt::Pixels pixels(size.x, size.y);
	auto scratch = ENGINE->renderHandler().createImage(size, CanvasScalingPolicy::IGNORE);
	Canvas canvas = scratch->getCanvas();
	canvas.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
	canvas.draw(image, Point(0, 0));
	for(int y = 0; y < size.y; ++y)
		for(int x = 0; x < size.x; ++x)
		{
			const auto c = canvas.getPixel(Point(x, y));
			auto * p = pixels.at(x, y);
			p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = c.a;
		}
	return pixels;
}

std::shared_ptr<IImage> loadTentLayer(int group, int frame, EImageBlitMode layer)
{
	ImageLocator locator(tentAnimation(), frame, group, layer);
	locator.originalDefFrame = true;
	locator.scalingFactor = 1;
	const auto image = ENGINE->renderHandler().loadImage(locator);
	if(!image || image->dimensions().x <= 0 || image->dimensions().y <= 0)
		return nullptr;
	return image;
}

std::optional<supportTentArt::Pixels> loadEmblem(const std::string & path)
{
	const ImagePath emblem = ImagePath::builtin(path);
	const auto * resources = CResourceHandler::get();
	if(path.empty() || !(resources->existsResource(emblem.addPrefix("SPRITES/")) || resources->existsResource(emblem)))
		return std::nullopt;
	ImageLocator locator(emblem, EImageBlitMode::SIMPLE);
	locator.scalingFactor = 1;
	const auto image = ENGINE->renderHandler().loadImage(locator);
	if(!image)
		return std::nullopt;
	return readPixels(image);
}
}

void AssetGenerator::registerSupportTentAssets()
{
	// Faction Tents recolour the player's installed original First Aid Tent at load
	// time, so no original-derived pixels ship with New Horizons.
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
		for(const auto & group : TENT_GROUPS)
			for(int frame = 0; frame < group.frames; ++frame)
			{
				const std::string key = faction;
				imageFiles[ImagePath::builtin(framePath(base, group, frame))] = [this, key, group, frame]()
				{
					return createSupportTentFrame(key, group.group, frame);
				};
				imageFiles[ImagePath::builtin(framePath(base, group, frame, "-SHADOW"))] = [this, group, frame]()
				{
					return copyImage(loadTentLayer(group.group, frame, EImageBlitMode::ONLY_SHADOW_HIDE_SELECTION));
				};
				ImageLocator locator(ImagePath::builtin(framePath(base, group, frame)), EImageBlitMode::COLORKEY);
				locator.generateOverlay = SharedImageLocator::OverlayMode::OVERLAY_OUTLINE;
				locator.overlayAlphaThreshold = 128;
				layout[group.group].push_back(locator);
			}
		// Generated layouts are looked up under the SPRITES/ prefix, like every original animation.
		animationFiles[AnimationPath::builtin("SPRITES/" + base)] = std::move(layout);
	}
}

AssetGenerator::CanvasPtr AssetGenerator::createSupportTentFrame(const std::string & faction, int group, int frame) const
{
	const auto stockImage = loadTentLayer(group, frame, EImageBlitMode::ONLY_BODY_HIDE_SELECTION);
	if(!stockImage)
		return nullptr;
	const auto stock = readPixels(stockImage);
	const auto & loaded = tentRecipe();
	const auto recipe = loaded.factions.find(faction);
	if(!loaded.recipe || recipe == loaded.factions.end())
		return copyPixels(stock);
	return copyPixels(supportTentArt::paintFrame(stock, *loaded.recipe, recipe->second,
		loadEmblem(recipe->second.emblem), group, frame));
}

AssetGenerator::CanvasPtr AssetGenerator::copyPixels(const supportTentArt::Pixels & pixels) const
{
	const Point size(pixels.width, pixels.height);
	auto result = ENGINE->renderHandler().createImage(size, CanvasScalingPolicy::IGNORE);
	Canvas canvas = result->getCanvas();
	canvas.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
	for(int y = 0; y < pixels.height; ++y)
		for(int x = 0; x < pixels.width; ++x)
		{
			const auto * p = pixels.at(x, y);
			if(p[3] != 0)
				canvas.drawPoint(Point(x, y), ColorRGBA(p[0], p[1], p[2], p[3]));
		}
	return result;
}

AssetGenerator::CanvasPtr AssetGenerator::copyImage(const std::shared_ptr<IImage> & image) const
{
	if(!image)
		return nullptr;
	const Point size = image->dimensions();
	auto result = ENGINE->renderHandler().createImage(size, CanvasScalingPolicy::IGNORE);
	Canvas canvas = result->getCanvas();
	canvas.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
	canvas.draw(image, Point(0, 0));
	return result;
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
	return copyImage(ENGINE->renderHandler().loadImage(locator));
}
