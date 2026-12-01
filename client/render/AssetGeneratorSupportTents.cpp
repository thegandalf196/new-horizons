/*
 * Faction First Aid Tent resources, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "StdInc.h"
#include "AssetGenerator.h"
#include "SupportTentArt.h"
#include "SupportTentFrameLayers.h"
#include "../GameEngine.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"
#include "IRenderHandler.h"
#include "CDefFile.h"
#include "IImageLoader.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/filesystem/GeneratedImageRecipes.h"
#include "../../lib/json/JsonNode.h"
#include <array>
#include <algorithm>
#include <stdexcept>

#ifdef VCMI_SDL3
#include <SDL3/SDL_pixels.h>
#else
#include <SDL_pixels.h>
#endif
#include <mutex>
#include <utility>

namespace
{
struct TentGroup
{
	int group;
	int frames;
	const char * state;
};
// Holding, hit, defend and death groups of the original First Aid Tent animation.
constexpr std::array<TentGroup, 4> TENT_GROUPS{{{2, 6, "idle"}, {3, 9, "hit"}, {4, 9, "defend"}, {5, 6, "destroyed"}}};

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
			for(const auto faction : generatedImageRecipes::supportTentFactions())
			{
				const std::string name(faction);
				loaded.factions[name] = supportTentArt::Recipe::factionFromJson(config["factions"][name]);
			}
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

}

supportTentArt::Pixels AssetGenerator::readPixels(const std::shared_ptr<IImage> & image)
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

namespace
{
/// Reads one def frame as raw palette indices: the special indices must keep their
/// meaning, which a blit to colours would lose (shadow alphas are applied at draw time).
class IndexedFrameLoader final : public IImageLoader
{
	supportTentArt::IndexedFrame & frame;
	size_t lineStart = 0;
	size_t position = 0;
public:
	explicit IndexedFrameLoader(supportTentArt::IndexedFrame & frame) : frame(frame) {}
	void init(Point spriteSize, Point margins, Point fullSize, SDL_Color * palette) override
	{
		if(spriteSize.x < 0 || spriteSize.y < 0 || margins.x < 0 || margins.y < 0
			|| margins.x + spriteSize.x > fullSize.x || margins.y + spriteSize.y > fullSize.y)
			throw std::runtime_error("Invalid First Aid Tent frame geometry");
		frame.width = fullSize.x;
		frame.height = fullSize.y;
		frame.index.assign(static_cast<size_t>(fullSize.x) * fullSize.y, 0);
		for(int i = 0; i < 256; ++i)
			frame.palette[i] = {palette[i].r, palette[i].g, palette[i].b};
		lineStart = position = static_cast<size_t>(margins.y) * fullSize.x + margins.x;
	}
	void load(size_t size, const ui8 * data) override
	{
		if(position + size > frame.index.size())
			throw std::runtime_error("First Aid Tent frame data overflows its frame");
		std::copy_n(data, size, frame.index.begin() + position);
		position += size;
	}
	void load(size_t size, ui8 color) override
	{
		if(position + size > frame.index.size())
			throw std::runtime_error("First Aid Tent frame data overflows its frame");
		std::fill_n(frame.index.begin() + position, size, color);
		position += size;
	}
	void endLine() override
	{
		lineStart += frame.width;
		position = lineStart;
	}
};

std::optional<supportTentArt::IndexedFrame> loadTentFrame(int group, int frame)
{
	const AnimationPath original = tentAnimation().addPrefix("SPRITES/");
	if(group < 0 || frame < 0 || !CResourceHandler::get()->existsResource(original))
		return std::nullopt;
	try
	{
		const CDefFile definition(original);
		if(!definition.hasFrame(frame, group))
			return std::nullopt;
		supportTentArt::IndexedFrame result;
		IndexedFrameLoader loader(result);
		definition.loadFrame(frame, group, loader);
		return result;
	}
	catch(const std::exception & error)
	{
		logGlobal->error("First Aid Tent frame %d/%d unreadable; the plain Tent is used: %s", group, frame, error.what());
		return std::nullopt;
	}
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
	return AssetGenerator::readPixels(image);
}
}

void AssetGenerator::registerSupportTentAssets()
{
	// Faction Tents recolour the player's installed original First Aid Tent at load
	// time, so no original-derived pixels ship with New Horizons.
	// The icon paths and their original sources are shared with the JSON validator.
	for(const auto faction : generatedImageRecipes::supportTentFactions())
	{
		const std::string key(faction);
		const std::string base = std::string("nh/support-review/faction-tents/") + key;
		for(const auto & icon : generatedImageRecipes::supportTentIcons())
		{
			const std::string_view file = icon.file;
			imageFiles[ImagePath::builtin(generatedImageRecipes::supportTentIconPath(key, file))] = [this, key, file]()
			{
				return file == "portrait-58x64.png" ? createSupportTentPortrait(key) : createSupportTentIcon(key, file == "small-32.png");
			};
		}

		AnimationLayoutMap layout;
		for(const auto & group : TENT_GROUPS)
			for(int frame = 0; frame < group.frames; ++frame)
			{
				imageFiles[ImagePath::builtin(framePath(base, group, frame))] = [this, key, group, frame]()
				{
					return createSupportTentFrame(key, group.group, frame);
				};
				imageFiles[ImagePath::builtin(framePath(base, group, frame, "-SHADOW"))] = [this, group, frame]()
				{
					const auto original = loadTentFrame(group.group, frame);
					return original ? copyPixels(supportTentArt::shadowPixels(*original)) : nullptr;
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
	const auto original = loadTentFrame(group, frame);
	if(!original)
		return nullptr;
	const auto stock = supportTentArt::bodyPixels(*original);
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
