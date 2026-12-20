/*
 * AcademyBuiltIconRuntimeTest.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 *
 * Loads the runtime-generated Academy town-list icons at each SDL2 image
 * scale. Opt-in paths also check detached Cabir animation descriptors,
 * authored icon bindings and private casting-glow resources. NH_VALIDATE_OUTLINE_ALPHA=1
 * instead checks private generated outline fixtures at native and 2x scale. SDL is constrained
 * to its dummy video/audio drivers and software renderer. ScreenHandler's existing constructor
 * clear/present stays on that dummy backend; the fixture has no event, input,
 * or presentation loop.
 */
#include "../StdInc.h"

#include "../GameEngine.h"
#include "../CMT.h"
#include "../battle/BattleConstants.h"
#include "../battle/CreatureAnimation.h"
#include "../widgets/MiscWidgets.h"
#include "../../lib/entities/artifact/CArtHandler.h"
#include "../../lib/entities/faction/CTownHandler.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/AsyncRunner.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/VCMIDirs.h"
#include "../../lib/filesystem/AdapterLoaders.h"
#include "../../lib/filesystem/CFilesystemLoader.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/logging/CBasicLogConfigurator.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/modding/ModScope.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/mapObjectConstructors/AObjectTypeHandler.h"
#include "../../lib/mapObjectConstructors/CObjectClassesHandler.h"
#include "../../lib/mapObjects/ObjectTemplate.h"

#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/CAnimation.h"
#include "render/IRenderHandler.h"
#include "render/IScreenHandler.h"
#include "MagiPaletteInspection.h"

#include "../../lib/json/JsonNode.h"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

[[noreturn]] void handleFatalError(const std::string & message, bool)
{
	throw std::runtime_error("Unexpected VCMI fatal error in Academy/Cabir resource fixture: " + message);
}

namespace
{
struct BuiltIcon
{
	const char * normal;
	const char * built;
	int nativeWidth;
	int nativeHeight;
};

struct AcademyPortrait
{
	const char * identifier;
	const char * image;
	const char * mask;
	int internalId;
	int defFrame;
	const char * smallImage = nullptr;
	const char * sourceAnimation = nullptr;
	int sourceFrame = -1;
};

constexpr std::array<BuiltIcon, 4> academyBuiltIcons{{
	{"NH_academy_fort_large_normal.png", "NH_academy_fort_large_built.png", 58, 64},
	{"NH_academy_fort_small_normal.png", "NH_academy_fort_small_built.png", 48, 32},
	{"NH_academy_village_large_normal.png", "NH_academy_village_large_built.png", 58, 64},
	{"NH_academy_village_small_normal.png", "NH_academy_village_small_built.png", 48, 32},
}};

constexpr std::array<AcademyPortrait, 14> academyPortraits{{
	{"gremlin", "cabir-handoff/cabir/icons/NH_cabir_handoff_icon_large.png", "", 28, 30,
		"cabir-handoff/cabir/icons/NH_cabir_handoff_icon_small.png"},
	{"masterGremlin", "cabir-handoff/cabir-master/icons/NH_cabir_master_handoff_icon_large.png", "", 29, 31,
		"cabir-handoff/cabir-master/icons/NH_cabir_master_handoff_icon_small.png"},
	{"stoneGargoyle", "NH_academy_stoneGargoyle_icon_large.png", "", 30, 32},
	{"obsidianGargoyle", "NH_academy_obsidianGargoyle_icon_large.png", "", 31, 33},
	{"ironGolem", "NH_academy_ironGolem_icon_large.png", "NH_academy_ironGolem_portrait_mask.png", 32, 34},
	{"stoneGolem", "NH_academy_stoneGolem_icon_large.png", "NH_academy_stoneGolem_portrait_mask.png", 33, 35},
	{"mage", "NH_academy_mageHolding_icon_large.png", "", 34, 36,
		"magi-vcmi-complete/icons/magi-small-32.png"},
	{"archMage", "magi-vcmi-complete/icons/archmagi-portrait-58x64.png", "", 35, 37,
		"magi-vcmi-complete/icons/archmagi-small-32.png"},
	{"genie", "NH_academy_genie_icon_large.png", "NH_academy_genie_portrait_mask.png", 36, 38},
	{"masterGenie", "NH_academy_masterGenie_icon_large.png", "NH_academy_masterGenie_portrait_mask.png", 37, 39},
	{"naga", "NH_academy_naga_icon_large.png", "NH_academy_naga_portrait_mask.png", 38, 40},
	{"nagaQueen", "NH_academy_nagaQueen_icon_large.png", "NH_academy_nagaQueen_portrait_mask.png", 39, 41},
	{"giant", "NH_academy_giant_icon_large.png", "NH_academy_giant_portrait_mask.png", 40, 42},
	{"titan", "NH_academy_titan_icon_large.png", "NH_academy_titan_portrait_mask.png", 41, 43},
}};

void require(bool condition, const std::string & message)
{
	if(!condition)
		throw std::runtime_error(message);
}

void setRequiredEnvironment(const char * name, const std::filesystem::path & value)
{
	if(setenv(name, value.c_str(), 1) != 0)
		throw std::runtime_error(std::string("Could not set ") + name);
}

class IsolatedProfile
{
	std::filesystem::path root;

public:
	IsolatedProfile(const std::filesystem::path & originalData)
	{
		char pathTemplate[] = "/tmp/vcmi-academy-built-icons.XXXXXX";
		char * createdPath = mkdtemp(pathTemplate);
		require(createdPath != nullptr, "Could not create isolated runtime-test profile");
		root = createdPath;

		setRequiredEnvironment("XDG_DATA_HOME", root / "data");
		setRequiredEnvironment("XDG_CONFIG_HOME", root / "config");
		setRequiredEnvironment("XDG_CACHE_HOME", root / "cache");
		setRequiredEnvironment("SDL_VIDEODRIVER", "dummy");
		setRequiredEnvironment("SDL_AUDIODRIVER", "dummy");
		setRequiredEnvironment("SDL_RENDER_DRIVER", "software");

		const auto userConfig = root / "config" / "vcmi";
		std::filesystem::create_directories(userConfig);
		std::filesystem::create_directories(root / "data" / "vcmi");
		std::filesystem::create_directories(root / "cache" / "vcmi");
		std::filesystem::create_directory_symlink(originalData, root / "data" / "vcmi" / "Data");

		// This profile activates only the built-in content and New Horizons. It
		// prevents the renderer exercise from reading or rewriting the user's
		// normal mod configuration.
		std::ofstream mods(userConfig / "modSettings.json");
		require(static_cast<bool>(mods), "Could not create isolated New Horizons mod settings");
		mods << R"({"activePreset":"academy-icon-runtime","presets":{"academy-icon-runtime":{"mods":["vcmi","new-horizons"],"settings":{}}}})";
		require(static_cast<bool>(mods), "Could not write isolated New Horizons mod settings");
	}

	~IsolatedProfile()
	{
		std::error_code ignored;
		std::filesystem::remove_all(root, ignored);
	}

	const std::filesystem::path & path() const { return root; }
};

void verifyDifferentPixels(const std::shared_ptr<IImage> & normal, const std::shared_ptr<IImage> & built,
		const BuiltIcon & icon)
{
	require(normal != nullptr, std::string("Could not load normal icon ") + icon.normal);
	require(built != nullptr, std::string("Could not generate built icon ") + icon.built);
	const Point size = normal->dimensions();
	require(size == built->dimensions(), std::string("Normal/built icon dimensions differ: ") + icon.built);
	require(size == Point(icon.nativeWidth, icon.nativeHeight), std::string("Unexpected native icon dimensions: ") + icon.built);

	Canvas normalCanvas(size, CanvasScalingPolicy::IGNORE);
	Canvas builtCanvas(size, CanvasScalingPolicy::IGNORE);
	normalCanvas.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
	builtCanvas.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
	normalCanvas.draw(normal, Point(0, 0));
	builtCanvas.draw(built, Point(0, 0));

	size_t changedPixels = 0;
	int minX = size.x;
	int minY = size.y;
	int maxX = -1;
	int maxY = -1;
	for(int y = 0; y < size.y; ++y)
	{
		for(int x = 0; x < size.x; ++x)
		{
			const Point pixel(x, y);
			if(normalCanvas.getPixel(pixel) != builtCanvas.getPixel(pixel))
			{
				++changedPixels;
				minX = std::min(minX, x);
				minY = std::min(minY, y);
				maxX = std::max(maxX, x);
				maxY = std::max(maxY, y);
			}
		}
	}
	require(changedPixels > 0, std::string("Built badge did not change pixels for ") + icon.built);
	require(minX >= size.x - 17 && minY >= size.y - 16,
		std::string("Built badge escaped its expected lower-right region: ") + icon.built);
	require(changedPixels * 10 < static_cast<size_t>(size.x * size.y),
		std::string("Built icon changed more than ten percent of its source pixels: ") + icon.built);
	std::cout << "  " << icon.built << ": " << changedPixels << " badge-different pixels in "
		<< minX << ',' << minY << ".." << maxX << ',' << maxY << '\n';
}

void drawImage(Canvas & canvas, const std::shared_ptr<IImage> & image, const Point & size)
{
	require(image != nullptr, "Could not load image needed for Academy portrait composition check");
	require(image->dimensions() == size, "Academy portrait input has unexpected native geometry");
	canvas.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
	canvas.draw(image, Point(0, 0));
}

ImagePath mountedSpritePath(const ImagePath & image)
{
	const std::string name = image.getOriginalName();
	if(name.rfind("SPRITES/", 0) == 0)
		return image;
	return ImagePath::builtin("SPRITES/" + name);
}

std::vector<ColorRGBA> captureImagePixels(const std::shared_ptr<IImage> & image, const Point & expectedSize,
		const std::string & description)
{
	require(image != nullptr, "Could not load " + description);
	require(image->dimensions() == expectedSize, description + " has unexpected native dimensions");
	Canvas canvas(expectedSize, CanvasScalingPolicy::IGNORE);
	canvas.drawColor(Rect(Point(0, 0), expectedSize), ColorRGBA(0, 0, 0, 0));
	canvas.draw(image, Point(0, 0));

	std::vector<ColorRGBA> pixels;
	pixels.reserve(static_cast<size_t>(expectedSize.x * expectedSize.y));
	for(int y = 0; y < expectedSize.y; ++y)
		for(int x = 0; x < expectedSize.x; ++x)
			pixels.push_back(canvas.getPixel(Point(x, y)));
	return pixels;
}

std::vector<ColorRGBA> captureScaledImagePixels(const std::shared_ptr<IImage> & image, const Point & nativeSize,
		int scale, const std::string & description)
{
	require(image != nullptr, "Could not load " + description);
	require(image->dimensions() == nativeSize, description + " has unexpected native dimensions");
	const Point renderedSize = nativeSize * scale;
	Canvas canvas(nativeSize, CanvasScalingPolicy::AUTO);
	canvas.drawColor(Rect(Point(0, 0), nativeSize), ColorRGBA(0, 0, 0, 0));
	canvas.draw(image, Point(0, 0));

	std::vector<ColorRGBA> pixels;
	pixels.reserve(static_cast<size_t>(renderedSize.x * renderedSize.y));
	for(int y = 0; y < renderedSize.y; ++y)
		for(int x = 0; x < renderedSize.x; ++x)
			pixels.push_back(canvas.getPixel(Point(x, y)));
	return pixels;
}

bool outlineAlphaValidationRequested()
{
	const char * value = std::getenv("NH_VALIDATE_OUTLINE_ALPHA");
	return value && std::string_view(value) == "1";
}

void mountOutlineAlphaFixture(IRenderHandler & renderer, const std::filesystem::path & profile)
{
	const auto directory = profile / "outline-alpha-fixture";
	std::filesystem::create_directories(directory / "NH_OutlineAlphaFixture");
	const auto source = renderer.createImage(Point(15, 15), CanvasScalingPolicy::IGNORE);
	auto canvas = source->getCanvas();
	canvas.drawColor(Rect(0, 0, 15, 15), ColorRGBA(0, 0, 0, 0));
	canvas.drawColor(Rect(6, 6, 3, 3), ColorRGBA(32, 96, 224, 96));
	canvas.drawColor(Rect(5, 7, 1, 1), ColorRGBA(32, 96, 224, 7));
	const auto sourcePath = directory / "NH_OutlineAlphaFixture" / "source.png";
	source->exportBitmap(boost::filesystem::path(sourcePath.string()));
	require(std::filesystem::is_regular_file(sourcePath), "Could not export private outline-alpha fixture");
	{
		std::ofstream descriptor(directory / "NH_OutlineAlphaFixture.json");
		descriptor << R"({"basepath":"NH_OutlineAlphaFixture/","overlayAlphaThreshold":64,"sequences":[
			{"group":0,"frames":["source.png"],"generateOverlay":1},
			{"group":1,"frames":["source.png"],"generateOverlay":1,"overlayAlphaThreshold":0},
			{"group":2,"frames":["source.png"],"generateOverlay":1,"overlayAlphaThreshold":128}]})";
		require(static_cast<bool>(descriptor), "Could not write private outline-alpha descriptor");
	}
	auto filesystem = std::make_unique<CFilesystemList>();
	filesystem->addLoader(std::make_unique<CFilesystemLoader>("SPRITES/",
		boost::filesystem::path(directory.string())), false);
	CResourceHandler::addFilesystem("data", "nh-outline-alpha-validation", std::move(filesystem));
}

void verifyOutlineAlphaFixture(IRenderHandler & renderer, int scale)
{
	const auto animation = renderer.loadAnimation(AnimationPath::builtin("NH_OutlineAlphaFixture"),
		EImageBlitMode::WITH_SHADOW_AND_SELECTION);
	require(animation != nullptr, "Could not load private outline-alpha animation");
	constexpr std::array<uint8_t, 3> thresholds{{64, 0, 128}};
	std::array<ImageLocator, 3> locators;
	std::array<std::shared_ptr<IImage>, 3> images;
	std::array<std::vector<ColorRGBA>, 3> unselected;
	std::array<std::vector<ColorRGBA>, 3> selected;
	const Point nativeSize(15, 15);
	for(size_t group = 0; group < thresholds.size(); ++group)
	{
		require(animation->size(group) == 1, "Outline-alpha fixture group must load its string frame");
		locators[group] = animation->getImageLocator(0, group);
		require(locators[group].image == ImagePath::builtin("NH_OutlineAlphaFixture/source.png")
			&& locators[group].generateOverlay == SharedImageLocator::OverlayMode::OVERLAY_OUTLINE
			&& locators[group].overlayAlphaThreshold == thresholds[group],
			"Loaded outline-alpha locator lost root inheritance or group override: group " + std::to_string(group));
		images[group] = animation->getImage(0, group, true);
		require(images[group] != nullptr, "Could not load outline-alpha fixture frame");
		images[group]->setOverlayColor(ColorRGBA(0, 0, 0, 0));
	}
	std::set<SharedImageLocator> cacheKeys{locators[0], locators[1]};
	require(cacheKeys.size() == 2, "Threshold 0 and 64 must have distinct image-cache keys for the same source");
	ENGINE->async().wait();
	for(size_t group = 0; group < thresholds.size(); ++group)
	{
		unselected[group] = captureScaledImagePixels(images[group], nativeSize, scale, "unselected outline-alpha fixture");
		images[group]->setOverlayColor(ColorRGBA(255, 215, 0, 255));
		selected[group] = captureScaledImagePixels(images[group], nativeSize, scale, "selected outline-alpha fixture");
		images[group]->setOverlayColor(ColorRGBA(0, 0, 0, 0));
	}
	require(unselected[0] == unselected[1] && unselected[0] == unselected[2],
		"Outline thresholds must not alter loaded body pixels");
	require(selected[0] != unselected[0] && selected[1] != unselected[1] && selected[0] != selected[1],
		"Loaded solid and legacy outlines must differ without sharing cached masks");
	require(selected[2] == unselected[2], "Threshold 128 must produce no outline for source alpha below 128");
	const auto maximumAlpha = [](const std::vector<ColorRGBA> & pixels)
	{
		return std::max_element(pixels.begin(), pixels.end(), [](const ColorRGBA & left, const ColorRGBA & right)
			{ return left.a < right.a; })->a;
	};
	require(maximumAlpha(selected[0]) == 255 && maximumAlpha(selected[1]) < 255,
		"Loaded solid outline must remain opaque while the legacy outline preserves faint source alpha");
	if(scale == 1)
	{
		const size_t fringe = 7 * nativeSize.x + 5;
		const size_t interior = 7 * nativeSize.x + 7;
		const auto & gold = selected[0][fringe];
		require(gold.a == 255 && gold.r > gold.g && gold.g > 0 && gold.b == 0,
			"Loaded solid outline must cover the sub-threshold fringe in gold");
		require(selected[1][fringe] == unselected[1][fringe]
			&& selected[0][interior] == unselected[0][interior],
			"Legacy nonzero fringe and solid silhouette interior must retain their body pixels");
	}
	for(size_t group = 0; group < thresholds.size(); ++group)
		require(captureScaledImagePixels(images[group], nativeSize, scale, "outline-alpha body after selection") == unselected[group],
			"Selection must not mutate shared outline-alpha body pixels");
	std::cout << "  Outline alpha: loaded root64/group0/group128, isolated cache, gold fringe and body preservation at "
		<< scale << "x\n";
}

using IndexedFrame = magiPaletteInspection::detail::Frame;

struct PaletteRemapFixture
{
	IndexedFrame source;
	PaletteRemap red;
	PaletteRemap blue;
};

bool isGreenPaletteColor(const magiPaletteInspection::detail::Rgb & color)
{
	return color.g > color.r + 12 && color.g > color.b + 12;
}

PaletteRemapFixture makeMagiPaletteRemapFixture()
{
	CDefFile definition(AnimationPath::builtin("SPRITES/PMAGEX.DEF"));
	require(definition.hasFrame(0, 0), "PMAGEX must have a first projectile frame for palette-remap checks");
	magiPaletteInspection::detail::FrameCapture loader;
	definition.loadFrame(0, 0, loader);
	PaletteRemapFixture fixture;
	fixture.source = loader.take();
	require(fixture.source.width > 0 && fixture.source.height > 0
		&& fixture.source.indices.size() == static_cast<size_t>(fixture.source.width * fixture.source.height),
		"PMAGEX indexed frame capture returned invalid source geometry");

	std::array<size_t, 256> populations{};
	for(int y = fixture.source.dataY; y < fixture.source.dataY + fixture.source.dataHeight; ++y)
	{
		for(int x = fixture.source.dataX; x < fixture.source.dataX + fixture.source.dataWidth; ++x)
		{
			const size_t offset = static_cast<size_t>(y * fixture.source.width + x);
			++populations[fixture.source.indices[offset]];
		}
	}

	for(size_t index = 8; index < populations.size(); ++index)
	{
		const auto & original = fixture.source.palette[index];
		if(populations[index] == 0 || !isGreenPaletteColor(original))
			continue;

		// Use only in-memory test mappings. These are conspicuously different so
		// alias-cache contamination or a late/no-op remap is easy to detect.
		fixture.red.emplace(static_cast<uint8_t>(index), std::array<uint8_t, 3>{{255, 24, 24}});
		fixture.blue.emplace(static_cast<uint8_t>(index), std::array<uint8_t, 3>{{24, 64, 255}});
	}
	require(!fixture.red.empty(), "PMAGEX frame 0 must contain used green palette entries to exercise recoloring");
	return fixture;
}

std::string paletteRemapJson(const PaletteRemap & paletteRemap)
{
	std::ostringstream json;
	json << R"({"defFile":"SPRITES/PMAGEX.DEF","defFrame":0,"defGroup":0,"paletteRemap":{)";
	bool first = true;
	for(const auto & [index, color] : paletteRemap)
	{
		if(!first)
			json << ',';
		first = false;
		json << '"' << static_cast<unsigned>(index) << "\":["
			<< static_cast<unsigned>(color[0]) << ','
			<< static_cast<unsigned>(color[1]) << ','
			<< static_cast<unsigned>(color[2]) << ']';
	}
	json << "}}";
	return json.str();
}

ImageLocator parsePaletteRemapLocator(const std::string & jsonText)
{
	JsonNode json(jsonText.c_str(), jsonText.size(), "palette-remap-runtime-test.json");
	return ImageLocator(json, EImageBlitMode::COLORKEY);
}

void requirePaletteRemapJsonRejected(const std::string & mapText, const std::string & description)
{
	const std::string jsonText = R"({"defFile":"SPRITES/PMAGEX.DEF","defFrame":0,"defGroup":0,"paletteRemap":)"
		+ mapText + '}';
	bool rejected = false;
	try
	{
		(void)parsePaletteRemapLocator(jsonText);
	}
	catch(const std::exception &)
	{
		rejected = true;
	}
	require(rejected, "Invalid palette remap JSON was accepted: " + description);
}

void verifyPaletteRemapJsonValidation()
{
	requirePaletteRemapJsonRejected(R"({"7":[1,2,3]})", "reserved palette index 7");
	requirePaletteRemapJsonRejected(R"({"256":[1,2,3]})", "palette index above 255");
	requirePaletteRemapJsonRejected(R"({"not-an-index":[1,2,3]})", "noninteger palette index");
	requirePaletteRemapJsonRejected(R"({"32":[1.5,2,3]})", "noninteger RGB channel");
	requirePaletteRemapJsonRejected(R"({"32":[1,2,256]})", "RGB channel above 255");
	requirePaletteRemapJsonRejected(R"({"32":[1,2]})", "non-RGB tuple");
}

struct VisiblePixelBounds
{
	int left = std::numeric_limits<int>::max();
	int top = std::numeric_limits<int>::max();
	int right = -1;
	int bottom = -1;

	bool operator==(const VisiblePixelBounds &) const = default;
};

VisiblePixelBounds visiblePixelBounds(const std::vector<ColorRGBA> & pixels, const Point & size)
{
	VisiblePixelBounds bounds;
	for(int y = 0; y < size.y; ++y)
	{
		for(int x = 0; x < size.x; ++x)
		{
			if(pixels[static_cast<size_t>(y * size.x + x)].a == 0)
				continue;
			bounds.left = std::min(bounds.left, x);
			bounds.top = std::min(bounds.top, y);
			bounds.right = std::max(bounds.right, x);
			bounds.bottom = std::max(bounds.bottom, y);
		}
	}
	return bounds;
}

int channelValue(const ColorRGBA & pixel, uint8_t channel)
{
	switch(channel)
	{
		case 0: return pixel.r;
		case 1: return pixel.g;
		case 2: return pixel.b;
		default: throw std::logic_error("Invalid RGB channel in palette-remap check");
	}
}

int64_t channelDifference(const std::vector<ColorRGBA> & pixels, uint8_t positive, uint8_t negative)
{
	int64_t total = 0;
	for(const ColorRGBA & pixel : pixels)
	{
		if(pixel.a != 0)
			total += channelValue(pixel, positive) - channelValue(pixel, negative);
	}
	return total;
}

size_t dominantPixelCount(const std::vector<ColorRGBA> & pixels, uint8_t positive, uint8_t negative)
{
	return static_cast<size_t>(std::count_if(pixels.begin(), pixels.end(), [positive, negative](const ColorRGBA & pixel)
	{
		return pixel.a != 0 && channelValue(pixel, positive) > channelValue(pixel, negative) + 16;
	}));
}

void verifyMagiPaletteRemap(IRenderHandler & renderer, const PaletteRemapFixture & fixture, int scale)
{
	ImageLocator originalLocator(AnimationPath::builtin("SPRITES/PMAGEX.DEF"), 0, 0, EImageBlitMode::COLORKEY);
	originalLocator.originalDefFrame = true;
	ImageLocator redLocator = parsePaletteRemapLocator(paletteRemapJson(fixture.red));
	ImageLocator blueLocator = parsePaletteRemapLocator(paletteRemapJson(fixture.blue));
	require(redLocator.originalDefFrame && blueLocator.originalDefFrame,
		"A mapped DEF frame must force exact-original-frame loading");
	require(redLocator.paletteRemap == fixture.red && blueLocator.paletteRemap == fixture.blue,
		"Palette remap JSON did not preserve its authored mappings");

	std::set<SharedImageLocator> cacheKeys;
	cacheKeys.insert(originalLocator);
	cacheKeys.insert(redLocator);
	cacheKeys.insert(blueLocator);
	require(cacheKeys.size() == 3,
		"Unmapped and distinct palette-remapped DEF frames must have independent image-cache keys");

	const Point nativeSize(fixture.source.width, fixture.source.height);
	const Point renderedSize = nativeSize * scale;
	auto originalBefore = renderer.loadImage(originalLocator);
	ENGINE->async().wait();
	const auto originalPixels = captureScaledImagePixels(originalBefore, nativeSize, scale, "original PMAGEX frame before maps");
	auto red = renderer.loadImage(redLocator);
	auto blue = renderer.loadImage(blueLocator);

	std::map<size_t, std::vector<ImageLocator>> layout;
	layout[0].push_back(redLocator);
	CAnimation flipped(AnimationPath::builtin("SPRITES/PMAGEX.DEF"), std::move(layout), EImageBlitMode::COLORKEY);
	flipped.createFlippedGroup(0, 1);
	const ImageLocator flippedLocator = flipped.getImageLocator(0, 1);
	require(flippedLocator.paletteRemap == fixture.red && flippedLocator.verticalFlip,
		"A flipped animation group must retain its frame palette map and flip flag");
	auto flippedRed = flipped.getImage(0, 1, true);
	auto originalAfter = renderer.loadImage(originalLocator);
	ENGINE->async().wait();

	const auto redPixels = captureScaledImagePixels(red, nativeSize, scale, "red-remapped PMAGEX frame");
	const auto bluePixels = captureScaledImagePixels(blue, nativeSize, scale, "blue-remapped PMAGEX frame");
	const auto originalAfterPixels = captureScaledImagePixels(originalAfter, nativeSize, scale, "original PMAGEX frame after maps");
	const auto flippedPixels = captureScaledImagePixels(flippedRed, nativeSize, scale, "flipped red-remapped PMAGEX frame");
	require(originalPixels == originalAfterPixels,
		"Loading palette-remapped aliases must not mutate or contaminate the original PMAGEX frame");
	require(visiblePixelBounds(originalPixels, renderedSize) == visiblePixelBounds(redPixels, renderedSize)
		&& visiblePixelBounds(originalPixels, renderedSize) == visiblePixelBounds(bluePixels, renderedSize),
		"Palette remapping must preserve the rendered projectile's visible bounds");

	for(int y = 0; y < renderedSize.y; ++y)
	{
		for(int x = 0; x < renderedSize.x; ++x)
		{
			const size_t offset = static_cast<size_t>(y * renderedSize.x + x);
			const size_t flipOffset = static_cast<size_t>(y * renderedSize.x + (renderedSize.x - 1 - x));
			require(flippedPixels[offset] == redPixels[flipOffset],
				"Flipped animation group must render the same mapped pixels with left/right orientation reversed");
		}
	}

	if(scale == 1)
	{
		std::array<bool, 256> mapped{};
		for(const auto & [index, color] : fixture.red)
			mapped[index] = true;

		size_t mappedSourcePixels = 0;
		size_t unchangedSourcePixels = 0;
		for(int y = 0; y < fixture.source.height; ++y)
		{
			for(int x = 0; x < fixture.source.width; ++x)
			{
				const size_t offset = static_cast<size_t>(y * fixture.source.width + x);
				const uint8_t index = fixture.source.indices[offset];
				if(mapped[index])
				{
					++mappedSourcePixels;
					const auto & redColor = fixture.red.at(index);
					const auto & blueColor = fixture.blue.at(index);
					const ColorRGBA redExpected(redColor[0], redColor[1], redColor[2], originalPixels[offset].a);
					const ColorRGBA blueExpected(blueColor[0], blueColor[1], blueColor[2], originalPixels[offset].a);
					require(redPixels[offset] == redExpected && bluePixels[offset] == blueExpected,
						"Mapped PMAGEX palette pixels must use the requested RGB while preserving source alpha");
				}
				else
				{
					++unchangedSourcePixels;
					require(redPixels[offset] == originalPixels[offset] && bluePixels[offset] == originalPixels[offset],
						"Unmapped PMAGEX pixels, including structural palette indices 0–7, must remain unchanged at 1x");
				}
			}
		}
		require(mappedSourcePixels > 0 && unchangedSourcePixels > 0,
			"Palette-remap check must cover both mapped and unchanged source pixels");
	}
	else
	{
		// xBRZ interpolates color at enlarged edges, so compare color trends and
		// geometry at output scale instead of assuming source-index-to-output-pixel
		// identity. Green source entries should now produce an observable red/blue
		// signal without changing the projectile footprint.
		require(channelDifference(redPixels, 0, 1) > channelDifference(originalPixels, 0, 1)
			&& dominantPixelCount(redPixels, 0, 1) > 0,
			"Red palette mapping must remain visible after xBRZ upscaling");
		require(channelDifference(bluePixels, 2, 1) > channelDifference(originalPixels, 2, 1)
			&& dominantPixelCount(bluePixels, 2, 1) > 0,
			"Blue palette mapping must remain visible after xBRZ upscaling");
	}
	std::cout << "  PMAGEX palette map/cache/flip at " << scale << "x preserves source and geometry\n";
}

void verifyCabirApproachImage(const ImagePath & configuredPath, const char * expectedImageName, const char * side)
{
	const ImagePath expectedPath = ImagePath::builtin(expectedImageName);
	require(configuredPath == expectedPath,
		std::string("Unexpected Cabir map-encounter image binding from ") + side + " approach");
	const ImagePath mountedPath = mountedSpritePath(configuredPath);
	require(CResourceHandler::get()->existsResource(mountedPath),
		std::string("Cabir map-encounter image resource is missing: ") + expectedImageName);
	const auto image = ENGINE->renderHandler().loadImage(mountedPath, EImageBlitMode::SIMPLE);
	const std::vector<ColorRGBA> pixels = captureImagePixels(image, Point(64, 64), expectedImageName);
	require(std::any_of(pixels.begin(), pixels.end(), [](const ColorRGBA & pixel) { return pixel.a != 0; }),
		std::string("Cabir map-encounter image is blank: ") + expectedImageName);
}

void verifyCabirAdventureMap(const CCreature & creature, const char * mapDescriptor,
		const char * leftEncounterImage, const char * rightEncounterImage)
{
	const auto handler = LIBRARY->objtypeh->getHandlerFor(Obj::MONSTER, creature.getId().num);
	require(handler != nullptr, "Cabir monster object handler is missing");
	const auto templates = handler->getTemplates();
	require(templates.size() == 1, "Cabir monster must resolve to one custom adventure-map template");
	require(templates.front() != nullptr, "Cabir monster template is null");
	const auto & objectTemplate = *templates.front();
	require(objectTemplate.id == Obj::MONSTER && objectTemplate.subid == creature.getId().num,
		"Cabir adventure-map template is not bound to its creature identity");
	require(objectTemplate.animationFile == AnimationPath::builtin(mapDescriptor),
		std::string("Cabir monster template does not use map descriptor ") + mapDescriptor);
	require(objectTemplate.getWidth() == 2 && objectTemplate.getHeight() == 2,
		"Cabir monster template must preserve its 2x2 adventure-map footprint");
	require(objectTemplate.isVisitable(), "Cabir monster template must remain visitable");

	for(int y = 0; y < 2; ++y)
	{
		for(int x = 0; x < 2; ++x)
		{
			const bool anchor = x == 0 && y == 0; // readJson reverses the declared mask into bottom-right-relative coordinates
			require(objectTemplate.isVisibleAt(x, y), "Cabir mapMask must keep every footprint tile visible");
			require(objectTemplate.isBlockedAt(x, y) == anchor
				&& objectTemplate.isVisitableAt(x, y) == anchor,
				"Cabir mapMask [VV, VA] must block and mark only the A anchor visitable");
		}
	}

	for(int dy = -1; dy <= 1; ++dy)
	{
		for(int dx = -1; dx <= 1; ++dx)
		{
			if(dx != 0 || dy != 0)
				require(objectTemplate.isVisitableFrom(dx, dy),
					"Cabir inherited visitableFrom must allow all eight surrounding approach tiles");
		}
	}

	auto & renderer = ENGINE->renderHandler();
	const auto mapAnimation = renderer.loadAnimation(objectTemplate.animationFile, EImageBlitMode::WITH_SHADOW);
	require(mapAnimation != nullptr && mapAnimation->size(0) >= 4,
		std::string("Cabir map descriptor must have at least four group-0 frames: ") + mapDescriptor);

	std::vector<std::vector<ColorRGBA>> distinctFrames;
	std::array<ImagePath, 4> mapFramePaths;
	for(size_t frame = 0; frame < 4; ++frame)
	{
		const auto locator = mapAnimation->getImageLocator(frame, 0);
		require(locator.image.has_value()
			&& CResourceHandler::get()->existsResource(mountedSpritePath(*locator.image)),
			std::string("Cabir map descriptor frame resource is missing: ") + mapDescriptor
			+ " frame " + std::to_string(frame));
		mapFramePaths[frame] = *locator.image;
		const auto pixels = captureImagePixels(mapAnimation->getImage(frame, 0, true), Point(64, 64),
			std::string(mapDescriptor) + " group-0 frame " + std::to_string(frame));
		require(std::any_of(pixels.begin(), pixels.end(), [](const ColorRGBA & pixel) { return pixel.a != 0; }),
			std::string("Cabir map frame is blank: ") + mapDescriptor + " frame " + std::to_string(frame));
		for(const auto & prior : distinctFrames)
			require(pixels != prior,
				std::string("Cabir map animation repeats a placeholder frame: ") + mapDescriptor);
		distinctFrames.push_back(pixels);
	}

	const char * compatibilityDescriptor = creature.getIndex() == 28 ? "AVWgrem0" : "AVWgrex0";
	const auto compatibilityAnimation = renderer.loadAnimation(
		AnimationPath::builtin(compatibilityDescriptor), EImageBlitMode::WITH_SHADOW);
	require(compatibilityAnimation && compatibilityAnimation->size(0) == 8,
		std::string("Cabir compatibility descriptor must preserve the legacy eight-frame group 0: ")
			+ compatibilityDescriptor);
	for(size_t frame = 0; frame < 8; ++frame)
	{
		const size_t sourceFrame = frame % mapFramePaths.size();
		const auto locator = compatibilityAnimation->getImageLocator(frame, 0);
		require(locator.image.has_value() && *locator.image == mapFramePaths[sourceFrame]
			&& CResourceHandler::get()->existsResource(mountedSpritePath(*locator.image)),
			std::string("Cabir compatibility frame does not reuse the unique map resource: ")
				+ compatibilityDescriptor + " frame " + std::to_string(frame));
		const auto pixels = captureImagePixels(compatibilityAnimation->getImage(frame, 0, true), Point(64, 64),
			std::string(compatibilityDescriptor) + " group-0 frame " + std::to_string(frame));
		require(pixels == distinctFrames[sourceFrame],
			std::string("Cabir compatibility alias changed its source map pixels: ") + compatibilityDescriptor
			+ " frame " + std::to_string(frame));
	}

	verifyCabirApproachImage(creature.mapAttackFromLeft, leftEncounterImage, "left");
	verifyCabirApproachImage(creature.mapAttackFromRight, rightEncounterImage, "right");
	require(creature.mapAttackFromLeft != creature.mapAttackFromRight,
		"Cabir left/right encounter images must be separately bound");
	std::cout << "  " << mapDescriptor << ": 2x2 visitable template, eight approaches, four distinct map frames, legacy alias and left/right encounter images\n";
}

void verifyFullBodyAcademyPortrait(const AcademyPortrait & portrait, const CCreature & creature)
{
	auto & renderer = ENGINE->renderHandler();
	const bool queen = std::string_view(portrait.identifier) == "nagaQueen";
	const bool stoneGargoyle = std::string_view(portrait.identifier) == "stoneGargoyle";
	const bool obsidianGargoyle = std::string_view(portrait.identifier) == "obsidianGargoyle";
	const AnimationPath source = AnimationPath::builtin(stoneGargoyle ? "CGARGO"
		: obsidianGargoyle ? "COGARG" : queen ? "CNAGAG" : "CNAGA");
	ImageLocator locator(source, 0, static_cast<int>(ECreatureAnimType::HOLDING), EImageBlitMode::ONLY_BODY_HIDE_SELECTION);
	locator.originalDefFrame = true;
	locator.scalingFactor = 1;
	const auto original = renderer.loadImage(locator);
	const Point sourceSize(450, 400);
	const auto originalPixels = captureImagePixels(original, sourceSize, "original Academy holding body");
	const auto bounds = visiblePixelBounds(originalPixels, sourceSize);
	const VisiblePixelBounds expectedBounds = stoneGargoyle ? VisiblePixelBounds{175, 196, 217, 266}
		: obsidianGargoyle ? VisiblePixelBounds{174, 188, 217, 266}
		: queen ? VisiblePixelBounds{177, 171, 260, 266}
		: VisiblePixelBounds{181, 182, 254, 266};
	require(bounds == expectedBounds, "Original Academy holding frame must include the complete native body");
	const Point bodySize(bounds.right - bounds.left + 1, bounds.bottom - bounds.top + 1);
	const Point fittedSize(stoneGargoyle ? 36 : obsidianGargoyle ? 33 : queen ? 53 : 52, 60);
	const Point size(58, 64);
	const Point origin((size.x - fittedSize.x) / 2, 2);

	Canvas body(bodySize, CanvasScalingPolicy::IGNORE);
	body.drawColor(Rect(Point(0, 0), bodySize), ColorRGBA(0, 0, 0, 0));
	for(int y = 0; y < bodySize.y; ++y)
		for(int x = 0; x < bodySize.x; ++x)
			body.drawPoint(Point(x, y), originalPixels[static_cast<size_t>((bounds.top + y) * sourceSize.x + bounds.left + x)]);
	Canvas fitted(fittedSize, CanvasScalingPolicy::IGNORE);
	fitted.drawColor(Rect(Point(0, 0), fittedSize), ColorRGBA(0, 0, 0, 0));
	fitted.drawScaled(body, Point(0, 0), fittedSize);

	const auto generated = renderer.loadImage(ImagePath::builtin(portrait.image), EImageBlitMode::SIMPLE);
	const auto actual = captureImagePixels(generated, size, "full-body Academy portrait");
	const auto backdrop = captureImagePixels(renderer.loadImage(
		ImagePath::builtin("NH_academy_creature_portrait_backdrop.png"), EImageBlitMode::SIMPLE), size, "Academy backdrop");
	size_t foregroundPixels = 0;
	size_t transparentGaps = 0;
	size_t tailPixels = 0;
	size_t headPixels = 0;
	for(int y = 0; y < size.y; ++y)
	{
		for(int x = 0; x < size.x; ++x)
		{
			const Point local(x - origin.x, y - origin.y);
			const size_t index = static_cast<size_t>(y * size.x + x);
			const bool inside = local.x >= 0 && local.y >= 0 && local.x < fittedSize.x && local.y < fittedSize.y;
			const ColorRGBA bodyPixel = inside ? fitted.getPixel(local) : ColorRGBA(0, 0, 0, 0);
			require(actual[index].a == 255, "Full-body portrait must keep its opaque Academy backdrop");
			if(bodyPixel.a != 0)
			{
				require(bodyPixel.a == 255 && actual[index] == bodyPixel,
					"Academy full-body portrait changed a nearest-scaled original body pixel");
				require(x >= 2 && x < size.x - 2 && y >= 2 && y < size.y - 2,
					"Academy full-body portrait escaped its two-pixel inset");
				++foregroundPixels;
				if(local.y >= fittedSize.y - 4)
					++tailPixels;
				if(local.y < 4)
					++headPixels;
			}
			else
			{
				require(actual[index] == backdrop[index], "Academy transparent gaps or inset erased the Academy backdrop");
				if(inside)
					++transparentGaps;
			}
		}
	}
	require(foregroundPixels > 0 && headPixels > 0 && tailPixels > 0 && transparentGaps > 0,
		"Full-body Academy portrait must retain its upper/lower body and transparent silhouette gaps");
	require(captureImagePixels(original, sourceSize, "Academy holding body after portrait generation") == originalPixels,
		"Portrait generation mutated the original cached battle frame");
	require(captureImagePixels(renderer.loadImage(AnimationPath::builtin("TWCRPORT"), creature.getIconIndex(), 0,
		EImageBlitMode::OPAQUE), size, "Academy registered large icon") == actual,
		"TWCRPORT alias must route recruitment and growth to the full-body Academy portrait");
	ImageLocator smallLocator(AnimationPath::builtin("CPRSMALL"), creature.getIconIndex(), 0, EImageBlitMode::COLORKEY);
	smallLocator.originalDefFrame = true;
	smallLocator.scalingFactor = 1;
	require(captureImagePixels(renderer.loadImage(smallLocator), Point(32, 32), "original Academy small icon")
		== captureImagePixels(renderer.loadImage(AnimationPath::builtin("CPRSMALL"), creature.getIconIndex(), 0,
			EImageBlitMode::COLORKEY), Point(32, 32), "registered Academy small icon"),
		"Full-body portrait must preserve the original CPRSMALL registration");
	std::cout << "  " << portrait.identifier << ": complete original holding body " << bodySize.x << 'x' << bodySize.y
		<< " fitted " << fittedSize.x << 'x' << fittedSize.y << "; " << transparentGaps
		<< " opaque-backdrop gaps, upper/lower body/inset and unchanged battle/small sources verified\n";
}

void verifyMageHoldingPortrait(const AcademyPortrait & portrait, const CCreature & creature)
{
	auto & renderer = ENGINE->renderHandler();
	const ImagePath sourcePath = ImagePath::builtin("magi-vcmi-complete/battle/magi/idle/000.png");
	const auto animation = renderer.loadAnimation(creature.animDefName, EImageBlitMode::SIMPLE);
	require(animation && animation->size(static_cast<size_t>(ECreatureAnimType::HOLDING)) > 0,
		"Selected Mage HOLDING group is missing");
	const auto frame = animation->getImageLocator(0, static_cast<size_t>(ECreatureAnimType::HOLDING));
	require(frame.image.has_value() && mountedSpritePath(*frame.image) == mountedSpritePath(sourcePath),
		"Mage portrait must use the selected HOLDING frame0 PNG, not a stock or generated head");
	ImageLocator sourceLocator(sourcePath, EImageBlitMode::SIMPLE);
	sourceLocator.scalingFactor = 1;
	const auto source = renderer.loadImage(sourceLocator);
	const Point sourceSize(450, 400);
	const auto before = captureImagePixels(source, sourceSize, "selected Mage HOLDING source before portrait");
	const Rect roi(178, 174, 36, 49); // exclusive opposite corner (214,223)
	const Point fittedSize(44, 60);
	const Point origin(7, 2);
	const Point size(58, 64);
	Canvas cropped(roi.dimensions(), CanvasScalingPolicy::IGNORE);
	cropped.drawColor(Rect(Point(0, 0), roi.dimensions()), ColorRGBA(0, 0, 0, 0));
	const auto sourceShadowPixels = std::count_if(before.begin(), before.end(), [](const ColorRGBA & pixel)
	{
		return pixel.a == 64 || pixel.a == 128;
	});
	require(sourceShadowPixels > 0, "Selected Mage battle source must retain its original shadow-alpha pixels");
	for(int y = 0; y < roi.h; ++y)
		for(int x = 0; x < roi.w; ++x)
		{
			const auto pixel = before[static_cast<size_t>((roi.y + y) * sourceSize.x + roi.x + x)];
			if(pixel.a == 255)
				cropped.drawPoint(Point(x, y), pixel);
		}
	Canvas fitted(fittedSize, CanvasScalingPolicy::IGNORE);
	fitted.drawColor(Rect(Point(0, 0), fittedSize), ColorRGBA(0, 0, 0, 0));
	fitted.drawScaled(cropped, Point(0, 0), fittedSize);
	const auto backdrop = renderer.loadImage(ImagePath::builtin("NH_academy_creature_portrait_backdrop.png"), EImageBlitMode::SIMPLE);
	const auto backdropPixels = captureImagePixels(backdrop, size, "unchanged Mage Academy backdrop");
	Canvas expected(size, CanvasScalingPolicy::IGNORE);
	expected.drawColor(Rect(Point(0, 0), size), ColorRGBA(0, 0, 0, 0));
	expected.draw(backdrop, Point(0, 0));
	expected.drawTransparent(fitted, origin, 1.0);
	const auto generated = renderer.loadImage(ImagePath::builtin(portrait.image), EImageBlitMode::SIMPLE);
	const auto actual = captureImagePixels(generated, size, "generated Mage upper-torso portrait");
	size_t bodyPixels = 0;
	for(int y = 0; y < size.y; ++y)
		for(int x = 0; x < size.x; ++x)
		{
			const size_t index = static_cast<size_t>(y * size.x + x);
			require(actual[index] == expected.getPixel(Point(x, y)) && actual[index].a == 255,
				"Mage portrait must match exact selected crop/fit pixels over opaque Academy backdrop");
			const Point local(x - origin.x, y - origin.y);
			const bool inside = local.x >= 0 && local.y >= 0 && local.x < fittedSize.x && local.y < fittedSize.y;
			if(inside && fitted.getPixel(local).a != 0)
			{
				require(x >= 2 && x < size.x - 2 && y >= 2 && y < size.y - 2,
					"Mage upper-torso body escaped its two-pixel inset");
				++bodyPixels;
			}
			else
				require(actual[index] == backdropPixels[index], "Mage portrait changed backdrop pixels in silhouette gaps/inset");
		}
	require(bodyPixels > 0, "Mage upper-torso portrait cannot be blank");
	require(captureImagePixels(renderer.loadImage(AnimationPath::builtin("TWCRPORT"), creature.getIconIndex(), 0,
		EImageBlitMode::OPAQUE), size, "registered Mage upper-torso icon") == actual,
		"Mage recruitment/growth TWCRPORT route must resolve the generated upper-torso composition");
	require(captureImagePixels(source, sourceSize, "selected Mage source after composition") == before,
		"Mage portrait composition mutated the shared battle source");
	std::cout << "  Mage: unchanged selected HOLDING source, ROI(178,174,36,49), fitted44x60 at7,2, backdrop and TWCRPORT verified\n";
}

void verifyAcademyPortrait(const AcademyPortrait & portrait)
{
	const auto creatureId = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "creature", std::string(portrait.identifier));
	require(creatureId.has_value(), std::string("Could not resolve core:") + portrait.identifier);
	const auto * creature = LIBRARY->creh->objects.at(static_cast<size_t>(*creatureId)).get();
	require(creature != nullptr, std::string("Missing creature core:") + portrait.identifier);
	require(creature->getIndex() == portrait.internalId,
		std::string("Creature ID ordering changed unexpectedly for core:") + portrait.identifier);
	require(creature->largeIconName == portrait.image,
		std::string("Creature large icon is not bound to authored route: core:") + portrait.identifier);

	auto & renderer = ENGINE->renderHandler();
	if(portrait.smallImage)
	{
		require(creature->smallIconName == portrait.smallImage,
			std::string("Creature small icon is not bound to authored route: core:") + portrait.identifier);

		const auto verifyBinding = [&](const char * imageName, const char * aliasName, const Point & expectedSize,
				EImageBlitMode mode)
		{
			const ImagePath iconPath = mountedSpritePath(ImagePath::builtin(imageName));
			require(CResourceHandler::get()->existsResource(iconPath),
				std::string("Authored creature icon resource is missing: ") + imageName);
			const auto authored = renderer.loadImage(iconPath, mode);
			const auto alias = renderer.loadImage(AnimationPath::builtin(aliasName), creature->getIconIndex(), 0, mode);
			require(authored && alias, std::string("Could not load authored creature icon: ") + imageName);
			require(authored->dimensions() == expectedSize && alias->dimensions() == expectedSize,
				std::string("Authored creature icon has unexpected native geometry: ") + imageName);

			Canvas authoredCanvas(expectedSize, CanvasScalingPolicy::IGNORE);
			Canvas aliasCanvas(expectedSize, CanvasScalingPolicy::IGNORE);
			authoredCanvas.drawColor(Rect(Point(0, 0), expectedSize), ColorRGBA(0, 0, 0, 0));
			aliasCanvas.drawColor(Rect(Point(0, 0), expectedSize), ColorRGBA(0, 0, 0, 0));
			authoredCanvas.draw(authored, Point(0, 0));
			aliasCanvas.draw(alias, Point(0, 0));

			const ColorRGBA firstPixel = authoredCanvas.getPixel(Point(0, 0));
			size_t nonuniformPixels = 0;
			for(int y = 0; y < expectedSize.y; ++y)
			{
				for(int x = 0; x < expectedSize.x; ++x)
				{
					const Point pixel(x, y);
					const ColorRGBA authoredPixel = authoredCanvas.getPixel(pixel);
					require(aliasCanvas.getPixel(pixel) == authoredPixel,
						std::string("Creature icon alias differs from authored pixels: ") + imageName);
					if(authoredPixel != firstPixel)
						++nonuniformPixels;
				}
			}
			require(nonuniformPixels > 0, std::string("Authored creature icon is blank: ") + imageName);
		};

		if(std::string_view(portrait.identifier) == "mage")
			verifyMageHoldingPortrait(portrait, *creature);
		else
			verifyBinding(portrait.image, "TWCRPORT", Point(58, 64), EImageBlitMode::OPAQUE);
		verifyBinding(portrait.smallImage, "CPRSMALL", Point(32, 32), EImageBlitMode::COLORKEY);
		std::cout << "  " << portrait.identifier << ": authored large/small icons bound at 58x64 and 32x32\n";
		return;
	}

	if(std::string_view(portrait.identifier) == "archMage")
		require(creature->smallIconName == "NH_ArchMageGreySmall:0:0",
			"Arch Mage must route its small icon through the palette-mapped CPRSMALL frame reference");
	else
		require(creature->smallIconName.empty(),
			std::string("Creature small icon must remain on its original CPRSMALL frame: core:") + portrait.identifier);
	if(std::string_view(portrait.identifier) == "naga" || std::string_view(portrait.identifier) == "nagaQueen"
		|| std::string_view(portrait.identifier) == "stoneGargoyle" || std::string_view(portrait.identifier) == "obsidianGargoyle")
	{
		verifyFullBodyAcademyPortrait(portrait, *creature);
		return;
	}

	constexpr Point size(58, 64);
	const auto generated = renderer.loadImage(ImagePath::builtin(portrait.image), EImageBlitMode::SIMPLE);
	const auto backdrop = renderer.loadImage(
		ImagePath::builtin("NH_academy_creature_portrait_backdrop.png"), EImageBlitMode::SIMPLE);
	const auto matte = renderer.loadImage(ImagePath::builtin(portrait.mask), EImageBlitMode::SIMPLE);
	const AnimationPath portraitSource = portrait.sourceAnimation
		? AnimationPath::builtin(portrait.sourceAnimation)
		: AnimationPath::builtin("TWCRPORT");
	const int portraitSourceFrame = portrait.sourceFrame >= 0 ? portrait.sourceFrame : portrait.defFrame;
	if(portrait.sourceAnimation)
	{
		const JsonPath sourceDescriptor = portraitSource.addPrefix("SPRITES/").toType<EResType::JSON>();
		require(CResourceHandler::get()->existsResource(sourceDescriptor),
			std::string("Mapped portrait animation descriptor is missing: ") + portrait.sourceAnimation);
	}
	ImageLocator sourceLocator;
	if(portrait.sourceAnimation)
	{
		const auto sourceAnimation = renderer.loadAnimation(portraitSource, EImageBlitMode::OPAQUE);
		require(sourceAnimation && sourceAnimation->size(0) > static_cast<size_t>(portraitSourceFrame),
			std::string("Portrait source animation/frame is missing: ") + portraitSource.getOriginalName());
		sourceLocator = sourceAnimation->getImageLocator(portraitSourceFrame, 0);
		require(sourceLocator.defFile.has_value()
			&& sourceLocator.defFile->getOriginalName().find("TWCRPORT") != std::string::npos
			&& sourceLocator.defFrame == portrait.defFrame && sourceLocator.defGroup == 0
			&& !sourceLocator.paletteRemap.empty(),
			"Arch Mage portrait alias must remap its authored TWCRPORT source frame through its palette map");
	}
	else
	{
		sourceLocator = ImageLocator(portraitSource, portraitSourceFrame, 0, EImageBlitMode::OPAQUE);
	}
	sourceLocator.scalingFactor = 1;
	sourceLocator.originalDefFrame = true;
	const auto original = renderer.loadImage(sourceLocator);

	Canvas generatedCanvas(size, CanvasScalingPolicy::IGNORE);
	Canvas backdropCanvas(size, CanvasScalingPolicy::IGNORE);
	Canvas matteCanvas(size, CanvasScalingPolicy::IGNORE);
	Canvas originalCanvas(size, CanvasScalingPolicy::IGNORE);
	drawImage(generatedCanvas, generated, size);
	drawImage(backdropCanvas, backdrop, size);
	drawImage(matteCanvas, matte, size);
	drawImage(originalCanvas, original, size);

	size_t foregroundPixels = 0;
	size_t backdropPixels = 0;
	for(int y = 0; y < size.y; ++y)
	{
		for(int x = 0; x < size.x; ++x)
		{
			const Point pixel(x, y);
			const ColorRGBA mask = matteCanvas.getPixel(pixel);
			require(mask.r == mask.g && mask.r == mask.b && (mask.r == 0 || mask.r == 255),
				std::string("Portrait matte is not binary grayscale: ") + portrait.mask);
			if(mask.r == 255)
			{
				++foregroundPixels;
				require(generatedCanvas.getPixel(pixel) == originalCanvas.getPixel(pixel),
					std::string("Generated portrait changed an original subject pixel: ") + portrait.image);
			}
			else
			{
				++backdropPixels;
				require(generatedCanvas.getPixel(pixel) == backdropCanvas.getPixel(pixel),
					std::string("Generated portrait has a non-authored background pixel: ") + portrait.image);
			}
		}
	}
	require(foregroundPixels > 0 && backdropPixels > 0, "Portrait matte must select both source and authored background");

	const auto remappedLarge = renderer.loadImage(AnimationPath::builtin("TWCRPORT"), creature->getIconIndex(), 0,
		EImageBlitMode::OPAQUE);
	Canvas remappedCanvas(size, CanvasScalingPolicy::IGNORE);
	drawImage(remappedCanvas, remappedLarge, size);
	for(int y = 0; y < size.y; ++y)
		for(int x = 0; x < size.x; ++x)
			require(remappedCanvas.getPixel(Point(x, y)) == generatedCanvas.getPixel(Point(x, y)),
				std::string("TWCRPORT creature alias did not route to generated portrait: ") + portrait.identifier);

	ImageLocator originalSmallLocator(AnimationPath::builtin("CPRSMALL"), creature->getIconIndex(), 0,
		EImageBlitMode::COLORKEY);
	originalSmallLocator.scalingFactor = 1;
	originalSmallLocator.originalDefFrame = true;
	const auto originalSmall = renderer.loadImage(originalSmallLocator);
	const auto mappedSmall = renderer.loadImage(AnimationPath::builtin("CPRSMALL"), creature->getIconIndex(), 0,
		EImageBlitMode::COLORKEY);
	require(originalSmall && mappedSmall && originalSmall->dimensions() == Point(32, 32)
		&& mappedSmall->dimensions() == Point(32, 32), "Original CPRSMALL creature icon is missing or changed geometry");
	std::shared_ptr<IImage> expectedSmall = originalSmall;
	if(std::string_view(portrait.identifier) == "archMage")
	{
		expectedSmall = renderer.loadImage(ImagePath::builtin(creature->smallIconName), EImageBlitMode::COLORKEY);
		require(expectedSmall && expectedSmall->dimensions() == Point(32, 32),
			"Arch Mage palette-mapped CPRSMALL reference is missing or changed geometry");
	}
	Canvas originalSmallCanvas(Point(32, 32), CanvasScalingPolicy::IGNORE);
	Canvas mappedSmallCanvas(Point(32, 32), CanvasScalingPolicy::IGNORE);
	Canvas expectedSmallCanvas(Point(32, 32), CanvasScalingPolicy::IGNORE);
	drawImage(originalSmallCanvas, originalSmall, Point(32, 32));
	drawImage(mappedSmallCanvas, mappedSmall, Point(32, 32));
	drawImage(expectedSmallCanvas, expectedSmall, Point(32, 32));
	size_t transparentSmallPixels = 0;
	for(int y = 0; y < 32; ++y)
	{
		for(int x = 0; x < 32; ++x)
		{
			const Point pixel(x, y);
			const ColorRGBA sourcePixel = originalSmallCanvas.getPixel(pixel);
			const ColorRGBA expected = expectedSmallCanvas.getPixel(pixel);
			if(sourcePixel.a < 255)
				++transparentSmallPixels;
			require(mappedSmallCanvas.getPixel(pixel) == expected,
				std::string("CPRSMALL registered icon did not match its source or authored alias for core:")
				+ portrait.identifier);
		}
	}
	require(transparentSmallPixels > 0, "CPRSMALL source is expected to remain a transparent cutout");
	std::cout << "  " << portrait.identifier << ": " << foregroundPixels << " preserved subject pixels, "
		<< backdropPixels << " authored backdrop pixels; CPRSMALL registration verified\n";
}

bool cabirAnimationValidationRequested()
{
	const char * value = std::getenv("NH_VALIDATE_CABIR_ANIMATIONS");
	return value && std::string_view(value) == "1";
}

void verifyMagiProjectileColors()
{
	constexpr std::array<std::array<uint8_t, 3>, 5> archMageRgb{{
		{{192, 32, 32}},
		{{224, 128, 128}},
		{{176, 32, 32}},
		{{224, 128, 128}},
		{{192, 32, 32}},
	}};
	constexpr std::array<std::array<uint8_t, 2>, 5> archMageAlpha{{
		{{255, 64}},
		{{255, 128}},
		{{255, 255}},
		{{255, 128}},
		{{255, 64}},
	}};
	const auto getCreature = [](const char * identifier) -> const CCreature *
	{
		const auto creatureId = LIBRARY->identifiers()->getIdentifier(
			ModScope::scopeGame(), "creature", std::string(identifier));
		require(creatureId.has_value(), std::string("Could not resolve core:") + identifier);
		const size_t index = static_cast<size_t>(*creatureId);
		require(index < LIBRARY->creh->objects.size(),
			std::string("Creature identifier is out of range: core:") + identifier);
		return LIBRARY->creh->objects[index].get();
	};
	const auto * mage = getCreature("mage");
	const auto * archMage = getCreature("archMage");
	require(mage != nullptr && archMage != nullptr, "Loaded Tower Mage definitions are missing");
	require(mage->animDefName == AnimationPath::builtin("magi-vcmi-complete/magi/NH_CMAGE.def"),
		"Mage must use its selected turbaned battle descriptor");
	require(mage->animation.projectileImageName == AnimationPath::builtin("magi-vcmi-complete/projectile/NH_PMAGEX.def"),
		"Mage must use its selected packed red projectile descriptor");
	require(archMage->animDefName == AnimationPath::builtin("magi-vcmi-complete/archmagi/NH_CAMAGE.def"),
		"Arch Mage must use its selected turbaned battle descriptor");
	require(mage->animation.projectileRay.empty(),
		"Mage must not inherit the Arch Mage procedural ray colour override");
	require(archMage->animation.attackClimaxFrame == 8,
		"Arch Mage procedural rays must retain the inherited attack climax frame 8");
	require(archMage->animation.projectileRay.size() == archMageRgb.size(),
		"Loaded Arch Mage must have exactly five procedural rays");

	for(size_t index = 0; index < archMageRgb.size(); ++index)
	{
		const RayColor & ray = archMage->animation.projectileRay[index];
		const auto & rgb = archMageRgb[index];
		const auto & alpha = archMageAlpha[index];
		require(ray.start == ColorRGBA(rgb[0], rgb[1], rgb[2], alpha[0]),
			"Loaded Arch Mage ray start color/alpha differs at ray " + std::to_string(index));
		require(ray.end == ColorRGBA(rgb[0], rgb[1], rgb[2], alpha[1]),
			"Loaded Arch Mage ray end color/alpha differs at ray " + std::to_string(index));
	}

	const std::array<const CCreature *, 2> magi{{mage, archMage}};
	const std::array<const char *, 2> identifiers{{"core:mage", "core:archMage"}};
	for(size_t index = 0; index < magi.size(); ++index)
	{
		const auto * creature = magi[index];
		require(!creature->hasBonusOfType(BonusType::NO_MELEE_PENALTY),
			std::string("Magi must retain the ordinary shooter melee penalty: ")
				+ identifiers[index]);
		require(creature->hasBonusOfType(BonusType::SHOOTER),
			"Magi must retain shooter status");
		require(creature->hasBonusOfType(BonusType::NO_DISTANCE_PENALTY),
			"Magi must retain their ranged-distance capability");
	}
	std::cout << "  Mage/Arch Mage: selected packed battle/projectile descriptors and five red Arch Mage rays\n";
}

AnimationPath normalizedAnimationSource(AnimationPath path)
{
	constexpr std::string_view spritePrefix = "SPRITES/";
	std::string name = path.getName();
	if(name.starts_with(spritePrefix))
		name.erase(0, spritePrefix.size());
	return AnimationPath::builtin(name);
}

AnimationPath animationPathInSprites(AnimationPath path)
{
	if(!path.getName().starts_with("SPRITES/"))
		path = path.addPrefix("SPRITES/");
	return path;
}

void verifyPaletteMap(const ImageLocator & locator, const std::string & description)
{
	require(locator.defFile.has_value() && locator.originalDefFrame && !locator.paletteRemap.empty(),
		description + " must use a palette-remapped original DEF frame locator");
	for(const auto & [index, color] : locator.paletteRemap)
	{
		(void)color;
		require(index >= 8, description + " must not remap reserved palette indices 0-7");
	}
}

std::shared_ptr<CAnimation> verifyCompletePaletteAlias(IRenderHandler & renderer,
	const char * aliasName, const char * sourceName)
{
	const AnimationPath aliasPath = AnimationPath::builtin(aliasName);
	const AnimationPath sourcePath = AnimationPath::builtin(sourceName);
	const JsonPath descriptorPath = aliasPath.addPrefix("SPRITES/").toType<EResType::JSON>();
	require(CResourceHandler::get()->existsResource(descriptorPath),
		std::string("Palette-remapped animation alias descriptor is missing: ") + aliasName);
	const auto alias = renderer.loadAnimation(aliasPath, EImageBlitMode::OPAQUE);
	const auto source = renderer.loadAnimation(sourcePath, EImageBlitMode::OPAQUE);
	require(alias && source, std::string("Could not load mapped animation alias or source: ") + aliasName);

	size_t totalFrames = 0;
	for(size_t group = 0; group < 64; ++group)
	{
		const size_t aliasFrames = alias->size(group);
		const size_t sourceFrames = source->size(group);
		require(aliasFrames == sourceFrames,
			std::string("Animation alias changed source group length: ") + aliasName
			+ " group " + std::to_string(group));
		for(size_t frame = 0; frame < aliasFrames; ++frame)
		{
			const ImageLocator locator = alias->getImageLocator(frame, group);
			require(locator.defFile.has_value()
				&& normalizedAnimationSource(*locator.defFile) == normalizedAnimationSource(sourcePath)
				&& locator.defGroup == static_cast<int>(group)
				&& locator.defFrame == static_cast<int>(frame),
				std::string("Animation alias changed source frame order: ") + aliasName
				+ " group " + std::to_string(group) + " frame " + std::to_string(frame));
			verifyPaletteMap(locator, std::string(aliasName) + " frame locator");
			++totalFrames;
		}
	}
	require(totalFrames > 0, std::string("Palette-remapped animation alias has no frames: ") + aliasName);
	std::cout << "  " << aliasName << ": " << totalFrames
		<< " source-matched frames across every group; all preserve reserved palette entries\n";
	return alias;
}

[[maybe_unused]] std::shared_ptr<CAnimation> verifyArchMagePortraitAlias(IRenderHandler & renderer)
{
	const AnimationPath aliasPath = AnimationPath::builtin("NH_ArchMageGreyPortrait");
	const JsonPath descriptorPath = aliasPath.addPrefix("SPRITES/").toType<EResType::JSON>();
	require(CResourceHandler::get()->existsResource(descriptorPath),
		"Arch Mage portrait alias JSON descriptor is missing");
	const auto alias = renderer.loadAnimation(aliasPath, EImageBlitMode::OPAQUE);
	require(alias && alias->size(0) == 1,
		"Arch Mage portrait alias must provide exactly its one authored frame");
	for(size_t group = 1; group < 64; ++group)
		require(alias->size(group) == 0, "Arch Mage portrait alias must not expose extra animation groups");

	const ImageLocator locator = alias->getImageLocator(0, 0);
	require(locator.defFile.has_value()
		&& normalizedAnimationSource(*locator.defFile) == AnimationPath::builtin("TWCRPORT.DEF")
		&& locator.defFrame == 37 && locator.defGroup == 0,
		"Arch Mage portrait alias must resolve to TWCRPORT frame 37");
	verifyPaletteMap(locator, "Arch Mage portrait alias");
	return alias;
}

void verifyMappedPalettePixels(IRenderHandler & renderer, const CAnimation & alias,
	size_t group, size_t frame, EImageBlitMode mode, const std::string & description, bool requireChangedPixel)
{
	ImageLocator mappedLocator = alias.getImageLocator(frame, group);
	verifyPaletteMap(mappedLocator, description);
	mappedLocator.layer = mode;
	mappedLocator.scalingFactor = 1;
	mappedLocator.originalDefFrame = true;
	ImageLocator sourceLocator(*mappedLocator.defFile, mappedLocator.defFrame, mappedLocator.defGroup, mode);
	sourceLocator.scalingFactor = 1;
	sourceLocator.originalDefFrame = true;

	const auto mappedImage = renderer.loadImage(mappedLocator);
	const auto sourceImage = renderer.loadImage(sourceLocator);
	require(mappedImage && sourceImage, description + " did not load both mapped and original source pixels");
	const Point nativeSize = sourceImage->dimensions();
	require(mappedImage->dimensions() == nativeSize, description + " changed source canvas dimensions");

	CDefFile sourceDef(animationPathInSprites(*mappedLocator.defFile));
	magiPaletteInspection::detail::FrameCapture capture;
	sourceDef.loadFrame(static_cast<size_t>(mappedLocator.defFrame), static_cast<size_t>(mappedLocator.defGroup), capture);
	const auto indexedFrame = capture.take();
	require(nativeSize == Point(indexedFrame.width, indexedFrame.height),
		description + " changed original DEF canvas geometry");
	const auto sourcePixels = captureImagePixels(sourceImage, nativeSize, description + " original");
	const auto mappedPixels = captureImagePixels(mappedImage, nativeSize, description + " mapped");
	bool changedPixel = false;
	size_t usedMappedEntries = 0;
	for(size_t offset = 0; offset < indexedFrame.indices.size(); ++offset)
	{
		ColorRGBA expected = sourcePixels[offset];
		const auto remap = mappedLocator.paletteRemap.find(indexedFrame.indices[offset]);
		if(remap != mappedLocator.paletteRemap.end())
		{
			++usedMappedEntries;
			expected = ColorRGBA(remap->second[0], remap->second[1], remap->second[2], expected.a);
			changedPixel = changedPixel || expected != sourcePixels[offset];
		}
		require(mappedPixels[offset] == expected,
			description + " runtime output did not apply only the authored palette map while preserving alpha");
	}
	if(requireChangedPixel)
		require(usedMappedEntries > 0 && changedPixel,
			description + " palette map did not change any used source color");
}

[[maybe_unused]] std::shared_ptr<CAnimation> verifyMappedFrameAlias(IRenderHandler & renderer, const char * aliasName,
	const char * sourceName, const std::vector<size_t> & sourceFrames, EImageBlitMode mode)
{
	const AnimationPath aliasPath = AnimationPath::builtin(aliasName);
	const AnimationPath sourcePath = AnimationPath::builtin(sourceName);
	const JsonPath descriptorPath = aliasPath.addPrefix("SPRITES/").toType<EResType::JSON>();
	require(CResourceHandler::get()->existsResource(descriptorPath),
		std::string("Mapped image alias descriptor is missing: ") + aliasName);
	const auto alias = renderer.loadAnimation(aliasPath, mode);
	require(alias && alias->size(0) == sourceFrames.size(),
		std::string("Mapped image alias has an unexpected frame count: ") + aliasName);
	for(size_t group = 1; group < 64; ++group)
		require(alias->size(group) == 0, std::string("Mapped image alias has an unexpected group: ") + aliasName);

	for(size_t frame = 0; frame < sourceFrames.size(); ++frame)
	{
		const ImageLocator locator = alias->getImageLocator(frame, 0);
		require(locator.defFile.has_value()
			&& normalizedAnimationSource(*locator.defFile) == normalizedAnimationSource(sourcePath)
			&& locator.defGroup == 0
			&& locator.defFrame == static_cast<int>(sourceFrames[frame]),
			std::string("Mapped image alias changed its original frame binding: ") + aliasName
			+ " frame " + std::to_string(frame));
		verifyPaletteMap(locator, std::string(aliasName) + " frame locator");
	}
	return alias;
}

void verifySelectedMageMap(IRenderHandler & renderer, const AnimationPath & source, const std::string & form)
{
	const auto mode = EImageBlitMode::WITH_SHADOW;
	const auto animation = renderer.loadAnimation(source, mode);
	require(animation && animation->size(0) == 30, form + " must have 30 adventure map frames");
	for(size_t frame = 0; frame < animation->size(0); ++frame)
	{
		const std::string name = "magi-vcmi-complete/map/" + form + "/" + boost::str(boost::format("%03d.png") % frame);
		const auto packed = ImagePath::builtin(name);
		const auto locator = animation->getImageLocator(frame, 0);
		require(locator.image && mountedSpritePath(*locator.image) == mountedSpritePath(packed), "Wrong packed frame for " + name);
		const auto selected = renderer.loadImage(mountedSpritePath(packed), EImageBlitMode::SIMPLE);
		const auto rendered = animation->getImage(frame, 0, true);
		require(captureImagePixels(rendered, Point(64, 64), name) == captureImagePixels(selected, Point(64, 64), name),
			"Adventure map changed the selected pixels for " + name);
	}
}

void verifyCartPopupForegrounds(IRenderHandler & renderer)
{
	const auto * cart = CreatureID(CreatureID::AMMO_CART).toCreature();
	size_t variants = 0;
	for(const auto & artifact : LIBRARY->arth->objects)
	{
		if(!artifact || artifact->getWarMachine() != CreatureID::AMMO_CART || artifact->getBattleAnimation().empty())
			continue;
		const auto faction = artifact->manufacturingFaction();
		if(!faction.isValid())
			continue;
		CCreaturePic popup(0, 0, cart, true, true, Point(), artifact.get());
		const auto size = popup.pos.dimensions();
		const auto backdrop = renderer.loadImage(faction.toFaction()->creatureBg130, EImageBlitMode::COLORKEY);
		const auto backgroundPixels = captureImagePixels(backdrop, size, artifact->getJsonKey());
		Canvas canvas(size, CanvasScalingPolicy::IGNORE);
		static_cast<CIntObject &>(popup).show(canvas);
		size_t foregroundPixels = 0;
		for(int y = 0; y < size.y; ++y)
			for(int x = 0; x < size.x; ++x)
				if(canvas.getPixel(Point(x, y)) != backgroundPixels[y * size.x + x])
					++foregroundPixels;
		require(foregroundPixels > 100, "Right-click preview shows only the faction backdrop for " + artifact->getJsonKey());
		++variants;
	}
	require(variants == 9, "Expected nine unique faction Ammo Cart previews");
}

void verifyTerekSpecialtyIcons(IRenderHandler & renderer)
{
	const auto * hero = HeroTypeID(HeroTypeID::decode("core:terek")).toHeroType();
	require(hero != nullptr, "Could not resolve Terek for specialty icon checks");
	const std::string stem = "newHorizons/heroSpecialties/TerekMensSanaInCorporeSano/";
	for(const int size : {32, 44})
	{
		const std::string suffix = std::to_string(size);
		const auto file = stem + "icon-" + suffix + ".png";
		require((size == 32 ? hero->iconSpecSmall : hero->iconSpecLarge) == file, "Unexpected Terek specialty icon binding");
		const auto source = renderer.loadImage(mountedSpritePath(ImagePath::builtin(file)), EImageBlitMode::SIMPLE);
		const auto expected = captureImagePixels(source, Point(size, size), file);
		const auto checkFrame = [&](const std::string & animation, size_t frame)
		{
			const auto frames = renderer.loadAnimation(AnimationPath::builtin(animation), EImageBlitMode::SIMPLE);
			require(frames && frame < frames->size(0), "Missing specialty animation frame for " + animation);
			const auto pixels = captureImagePixels(frames->getImage(frame, 0, true), Point(size, size), animation);
			require(pixels == expected, "Wrong Terek specialty image in " + animation);
		};
		checkFrame("UN" + suffix, hero->getIconIndex());
		checkFrame(stem + suffix, 0);
	}
}

[[maybe_unused]] void verifyGeneratedImageMatchesAlias(IRenderHandler & renderer, const ImagePath & generatedPath,
	const CAnimation & alias, size_t frame, EImageBlitMode mode, const Point & expectedSize,
	const std::string & description)
{
	ImageLocator aliasLocator = alias.getImageLocator(frame, 0);
	aliasLocator.layer = mode;
	aliasLocator.scalingFactor = 1;
	aliasLocator.originalDefFrame = true;
	const auto expected = renderer.loadImage(aliasLocator);
	const auto generated = renderer.loadImage(generatedPath, mode);
	require(expected && generated && expected->dimensions() == expectedSize
		&& generated->dimensions() == expectedSize,
		description + " did not preserve its source frame geometry");
	const auto expectedPixels = captureImagePixels(expected, expectedSize, description + " mapped source");
	const auto generatedPixels = captureImagePixels(generated, expectedSize, description + " generated route");
	require(generatedPixels == expectedPixels,
		description + " generated image differs from the exact palette-mapped source frame");
}

void verifyArchMageSmallAndEncounterImages(IRenderHandler & renderer)
{
	const auto getCreature = [](const char * identifier) -> const CCreature *
	{
		const auto creatureId = LIBRARY->identifiers()->getIdentifier(
			ModScope::scopeGame(), "creature", std::string(identifier));
		require(creatureId.has_value(), std::string("Could not resolve core:") + identifier);
		return LIBRARY->creh->objects.at(static_cast<size_t>(*creatureId)).get();
	};
	const auto * mage = getCreature("mage");
	const auto * archMage = getCreature("archMage");
	require(mage && archMage, "Loaded Mage/Arch Mage definitions are missing for map/icon palette checks");
	require(mage->smallIconName == "magi-vcmi-complete/icons/magi-small-32.png"
		&& archMage->smallIconName == "magi-vcmi-complete/icons/archmagi-small-32.png",
		"Both Magi must use their selected packed small portraits");
	const auto verifyEncounter = [&](const ImagePath & actualPath, const char * expectedPath)
	{
		require(actualPath == ImagePath::builtin(expectedPath), "Magi encounter binding differs from the selected packed resource");
		const auto source = renderer.loadImage(mountedSpritePath(actualPath), EImageBlitMode::SIMPLE);
		const auto registered = renderer.loadImage(actualPath, EImageBlitMode::SIMPLE);
		require(source && registered && source->dimensions() == Point(64, 64)
			&& registered->dimensions() == source->dimensions(), "Selected Magi encounter must retain native 64x64 geometry");
		require(captureImagePixels(source, source->dimensions(), "packed Magi encounter")
			== captureImagePixels(registered, registered->dimensions(), "registered Magi encounter"),
			"Magi encounter route changed the selected packed pixels");
	};
	verifyEncounter(mage->mapAttackFromRight, "magi-vcmi-complete/icons/magi-map-attack-68.png");
	verifyEncounter(mage->mapAttackFromLeft, "magi-vcmi-complete/icons/magi-map-attack-69.png");
	verifyEncounter(archMage->mapAttackFromRight, "magi-vcmi-complete/icons/archmagi-map-attack-70.png");
	verifyEncounter(archMage->mapAttackFromLeft, "magi-vcmi-complete/icons/archmagi-map-attack-71.png");

	std::cout << "  Magi selected encounter pixels and native geometry verified\n";
}

void verifyArchMageAdventureMap()
{
	const auto archMageId = LIBRARY->identifiers()->getIdentifier(
		ModScope::scopeGame(), "creature", std::string("archMage"));
	require(archMageId.has_value(), "Could not resolve core:archMage for its adventure-map template");
	const auto * archMage = LIBRARY->creh->objects.at(static_cast<size_t>(*archMageId)).get();
	require(archMage != nullptr && archMage->getIndex() == 35, "Unexpected Arch Mage creature definition");

	const auto handler = LIBRARY->objtypeh->getHandlerFor(Obj::MONSTER, archMage->getId().num);
	require(handler != nullptr, "Arch Mage monster object handler is missing");
	const auto templates = handler->getTemplates();
	require(templates.size() == 1 && templates.front() != nullptr,
		"Arch Mage must resolve to one dedicated adventure-map template");
	const auto & objectTemplate = *templates.front();
	require(objectTemplate.id == Obj::MONSTER && objectTemplate.subid == archMage->getId().num,
		"Arch Mage adventure-map template is not bound to its creature identity");
	const AnimationPath mapPath = AnimationPath::builtin("AVWmagx0.def");
	require(objectTemplate.animationFile == mapPath,
		"Arch Mage adventure-map template must retain its selected original AVWmagx0.def route");
	require(objectTemplate.getWidth() == 2 && objectTemplate.getHeight() == 2 && objectTemplate.isVisitable(),
		"Arch Mage must preserve the 2x2 visitable monster footprint");
	for(int y = 0; y < 2; ++y)
	{
		for(int x = 0; x < 2; ++x)
		{
			const bool anchor = x == 0 && y == 0; // readJson reverses the mask into bottom-right-relative coordinates
			require(objectTemplate.isVisibleAt(x, y), "Arch Mage mapMask must keep every footprint tile visible");
			require(objectTemplate.isBlockedAt(x, y) == anchor && objectTemplate.isVisitableAt(x, y) == anchor,
				"Arch Mage mapMask [VV, VA] must block and mark only its A anchor visitable");
		}
	}
	for(int dy = -1; dy <= 1; ++dy)
	{
		for(int dx = -1; dx <= 1; ++dx)
		{
			if(dx != 0 || dy != 0)
				require(objectTemplate.isVisitableFrom(dx, dy),
					"Arch Mage must allow all eight surrounding visit approaches");
		}
	}

	auto & renderer = ENGINE->renderHandler();
	verifySelectedMageMap(renderer, mapPath, "archmagi");

	const auto mageId = LIBRARY->identifiers()->getIdentifier(
		ModScope::scopeGame(), "creature", std::string("mage"));
	require(mageId.has_value(), "Could not resolve core:mage for map-animation preservation");
	const auto * mage = LIBRARY->creh->objects.at(static_cast<size_t>(*mageId)).get();
	require(mage != nullptr, "Loaded Mage definition is missing for map-animation preservation");
	const auto mageHandler = LIBRARY->objtypeh->getHandlerFor(Obj::MONSTER, mage->getId().num);
	require(mageHandler != nullptr, "Mage monster object handler is missing");
	const auto mageTemplates = mageHandler->getTemplates();
	require(std::any_of(mageTemplates.begin(), mageTemplates.end(), [](const auto & entry)
		{ return entry && entry->animationFile == AnimationPath::builtin("AVWmage0"); }),
		"Base Mage must retain its original AVWmage0 adventure-map animation");
	verifySelectedMageMap(renderer, AnimationPath::builtin("AVWmage0"), "magi");
	std::cout << "  Both Magi map templates display the 30 selected 64x64 frames\n";
}

void verifyMagiPaletteAliases(IRenderHandler & renderer)
{
	constexpr std::array<std::pair<size_t, size_t>, 18> selectedGroups{{
		{0, 8}, {1, 11}, {2, 8}, {3, 6}, {4, 11}, {5, 8}, {7, 2}, {8, 2}, {9, 2},
		{10, 2}, {11, 10}, {12, 10}, {13, 10}, {14, 13}, {15, 13}, {16, 13}, {20, 2}, {21, 2}
	}};
	for(const char * path : {"magi-vcmi-complete/magi/NH_CMAGE.def", "magi-vcmi-complete/archmagi/NH_CAMAGE.def"})
	{
		const auto selected = renderer.loadAnimation(AnimationPath::builtin(path), EImageBlitMode::SIMPLE);
		require(selected != nullptr, "Selected packed Magi animation is missing");
		for(const auto & [group, count] : selectedGroups)
		{
			require(selected->size(group) == count, "Selected packed Magi group changed its frame count");
			for(size_t frame = 0; frame < count; ++frame)
			{
				const auto locator = selected->getImageLocator(frame, group);
				require(locator.image.has_value() && CResourceHandler::get()->existsResource(mountedSpritePath(*locator.image)),
					"Selected Magi descriptor must resolve its packed PNG frame");
				const auto original = renderer.loadImage(mountedSpritePath(*locator.image), EImageBlitMode::SIMPLE);
				const auto before = captureImagePixels(original, Point(450, 400), "packed Magi battle source");
				const auto actual = selected->getImage(frame, group, true);
				require(captureImagePixels(actual, Point(450, 400), "selected Magi descriptor frame") == before,
					"Selected Magi descriptor changed its packed frame pixels or native geometry");
				require(captureImagePixels(original, Point(450, 400), "packed Magi source after descriptor load") == before,
					"Selected Magi descriptor load mutated its cached source image");
			}
		}
	}

	const auto selectedProjectile = renderer.loadAnimation(
		AnimationPath::builtin("magi-vcmi-complete/projectile/NH_PMAGEX.def"), EImageBlitMode::SIMPLE);
	require(selectedProjectile && selectedProjectile->size(0) == 9,
		"Selected packed Magi projectile must retain its nine angles");
	for(size_t frame = 0; frame < 9; ++frame)
	{
		const auto locator = selectedProjectile->getImageLocator(frame, 0);
		require(locator.image.has_value(), "Selected projectile must resolve a packed PNG");
		const auto source = renderer.loadImage(mountedSpritePath(*locator.image), EImageBlitMode::SIMPLE);
		const auto before = captureImagePixels(source, Point(30, 30), "packed Magi projectile source");
		require(captureImagePixels(selectedProjectile->getImage(frame, 0, true), Point(30, 30), "selected projectile angle") == before,
			"Selected projectile changed its packed pixels or native geometry");
		require(captureImagePixels(source, Point(30, 30), "projectile source after descriptor load") == before,
			"Selected projectile load mutated its cached source");
	}

	// Retained legacy aliases test the palette facility independently of current
	// creature selection; the selected turbaned frames are checked above.
	const auto mageProjectile = verifyCompletePaletteAlias(renderer, "NH_MageRedProjectile.def", "PMAGEX.DEF");
	verifyMappedPalettePixels(renderer, *mageProjectile, 0, 0, EImageBlitMode::COLORKEY,
		"Independent legacy Mage projectile palette alias", true);
	verifyArchMageSmallAndEncounterImages(renderer);
	verifyArchMageAdventureMap();
}

void exportMappedMagiPreviews(IRenderHandler & renderer, const std::filesystem::path & destination)
{
	const auto previewDirectory = destination / "mapped-runtime-aliases";
	require(std::filesystem::create_directory(previewDirectory),
		"Mapped alias preview subdirectory must be new under the explicitly opted-in /tmp destination");
	const auto exportFrame = [&](const AnimationPath & animationPath, size_t group, size_t frame,
		EImageBlitMode mode, const std::string & filename)
	{
		const auto animation = renderer.loadAnimation(animationPath, mode);
		require(animation && animation->size(group) > frame,
			"Opt-in mapped alias preview frame is unavailable: " + filename);
		const auto image = animation->getImage(frame, group, true);
		require(image != nullptr, "Could not render opt-in mapped alias preview: " + filename);
		image->exportBitmap(boost::filesystem::path((previewDirectory / filename).string()));
	};
	exportFrame(AnimationPath::builtin("magi-vcmi-complete/archmagi/NH_CAMAGE.def"), 2, 0,
		EImageBlitMode::WITH_SHADOW_AND_SELECTION, "archmage_standing_g2_f0.png");
	exportFrame(AnimationPath::builtin("magi-vcmi-complete/archmagi/NH_CAMAGE.def"), 14, 8,
		EImageBlitMode::WITH_SHADOW_AND_SELECTION, "archmage_shooting_g14_f8.png");
	const auto exportImage = [&](const char * path, const char * filename)
	{
		const auto image = renderer.loadImage(ImagePath::builtin(path), EImageBlitMode::SIMPLE);
		require(image != nullptr, "Selected packed portrait preview is unavailable");
		image->exportBitmap(boost::filesystem::path((previewDirectory / filename).string()));
	};
	exportImage("magi-vcmi-complete/icons/archmagi-portrait-58x64.png", "archmage_portrait_source.png");
	exportImage("magi-vcmi-complete/icons/archmagi-small-32.png", "archmage_small_icon.png");
	exportImage("magi-vcmi-complete/icons/archmagi-map-attack-70.png", "archmage_encounter_right.png");
	exportImage("magi-vcmi-complete/icons/archmagi-map-attack-71.png", "archmage_encounter_left.png");
	for(const size_t frame : {size_t(0), size_t(15), size_t(29)})
		exportFrame(AnimationPath::builtin("AVWmagx0"), 0, frame,
			EImageBlitMode::WITH_SHADOW, "archmage_map_f" + std::to_string(frame) + ".png");
	for(size_t frame = 0; frame < 9; ++frame)
		exportFrame(AnimationPath::builtin("magi-vcmi-complete/projectile/NH_PMAGEX.def"), 0, frame,
			EImageBlitMode::COLORKEY, "mage_projectile_f" + std::to_string(frame) + ".png");
}

void verifyCabirAnimation(const char * descriptorName, bool master)
{
	const char * creatureIdentifier = master ? "masterGremlin" : "gremlin";
	const int expectedCreatureId = master ? 29 : 28;
	const auto creatureId = LIBRARY->identifiers()->getIdentifier(
		ModScope::scopeGame(), "creature", std::string(creatureIdentifier));
	require(creatureId.has_value(), std::string("Could not resolve core:") + creatureIdentifier);
	const auto * creature = LIBRARY->creh->objects.at(static_cast<size_t>(*creatureId)).get();
	require(creature != nullptr && creature->getIndex() == expectedCreatureId,
		std::string("Unexpected Cabir creature binding for core:") + creatureIdentifier);
	require(creature->hasBonusOfType(BonusType::SHOOTER),
		std::string("Cabir creature must retain shooter ability: core:") + creatureIdentifier);
	require(creature->getBaseShots() > 0,
		std::string("Cabir creature must retain positive ammunition: core:") + creatureIdentifier);
	require(!creature->hasBonusOfType(BonusType::NO_MELEE_PENALTY),
		std::string("Cabir shooter must retain the ordinary melee damage penalty: core:") + creatureIdentifier);
	if(master)
		require(creature->hasBonusOfType(BonusType::SPELLCASTER),
			"Cabir Master must retain its creature repair ability");

	auto & renderer = ENGINE->renderHandler();
	const AnimationPath descriptorPath = AnimationPath::builtin(descriptorName);
	require(creature->animDefName == descriptorPath,
		std::string("Cabir creature animation does not use its dedicated descriptor: core:")
			+ creatureIdentifier);
	const auto animation = renderer.loadAnimation(descriptorPath, EImageBlitMode::WITH_SHADOW_AND_SELECTION);
	require(animation != nullptr, std::string("Could not load creature animation: ") + descriptorName);
	const auto standingGroup = static_cast<size_t>(ECreatureAnimType::HOLDING);
	const auto standing = animation->getImage(0, standingGroup, true);
	require(standing != nullptr, "Cabir standing frame is missing");
	standing->setOverlayColor(ColorRGBA(0, 0, 0, 0));
	const auto unselected = captureImagePixels(standing, standing->dimensions(), "Cabir unselected contour");
	standing->setOverlayColor(ColorRGBA(255, 255, 0, 255));
	const auto selected = captureImagePixels(standing, standing->dimensions(), "Cabir selected contour");
	standing->setOverlayColor(ColorRGBA(0, 0, 0, 0));
	require(unselected != selected, "Cabir selection must draw an actual silhouette outline");

	std::vector<ECreatureAnimType> requiredGroups{
		ECreatureAnimType::MOVING,
		ECreatureAnimType::HOLDING,
		ECreatureAnimType::HITTED,
		ECreatureAnimType::DEFENCE,
		ECreatureAnimType::DEATH,
		ECreatureAnimType::ATTACK_UP,
		ECreatureAnimType::ATTACK_FRONT,
		ECreatureAnimType::ATTACK_DOWN,
		ECreatureAnimType::SHOOT_UP,
		ECreatureAnimType::SHOOT_FRONT,
		ECreatureAnimType::SHOOT_DOWN,
	};
	if(master)
		requiredGroups.push_back(ECreatureAnimType::CAST_FRONT);

	for(const auto group : requiredGroups)
	{
		const size_t groupId = static_cast<size_t>(group);
		const size_t frameCount = animation->size(groupId);
		require(frameCount > 0, std::string("Required Cabir animation group is empty: ")
			+ descriptorName + " group " + std::to_string(groupId));

		for(size_t frame = 0; frame < frameCount; ++frame)
		{
			const auto locator = animation->getImageLocator(frame, groupId);
			require(locator.image.has_value()
				&& CResourceHandler::get()->existsResource(mountedSpritePath(*locator.image)),
				std::string("Cabir descriptor frame resource is missing: ") + descriptorName
				+ " group " + std::to_string(groupId) + " frame " + std::to_string(frame));
			require(animation->getImage(frame, groupId, true) != nullptr,
				std::string("Could not load Cabir animation frame: ") + descriptorName
				+ " group " + std::to_string(groupId) + " frame " + std::to_string(frame));
		}
	}

	const std::vector<ECreatureAnimType> multiFrameGroups{
		ECreatureAnimType::MOVING,
		ECreatureAnimType::ATTACK_UP,
		ECreatureAnimType::ATTACK_FRONT,
		ECreatureAnimType::ATTACK_DOWN,
		ECreatureAnimType::SHOOT_UP,
		ECreatureAnimType::SHOOT_FRONT,
		ECreatureAnimType::SHOOT_DOWN,
		ECreatureAnimType::DEATH,
	};
	for(const auto group : multiFrameGroups)
		require(animation->size(static_cast<size_t>(group)) > 1,
			std::string("Cabir motion group must contain multiple frames: ") + descriptorName
			+ " group " + std::to_string(static_cast<size_t>(group)));

	if(master)
	{
		require(animation->size(static_cast<size_t>(ECreatureAnimType::CAST_FRONT)) > 1,
			std::string("Cabir Master cast group must contain multiple frames: ") + descriptorName);
	}

	require(creature->animation.projectileImageName == AnimationPath::builtin("CPRGOGX.DEF"),
		std::string("Cabir creature must use the original Gog missile animation resource: core:")
			+ creatureIdentifier);
	require(creature->animation.attackClimaxFrame == 3,
		std::string("Cabir creature must release at the authored attack climax frame 3: core:") + creatureIdentifier);
	for(const auto group : {ECreatureAnimType::SHOOT_UP, ECreatureAnimType::SHOOT_FRONT, ECreatureAnimType::SHOOT_DOWN})
		require(animation->size(static_cast<size_t>(group)) >= static_cast<size_t>(creature->animation.attackClimaxFrame),
			std::string("Cabir shooting animation must contain its projectile release frame: ") + descriptorName
			+ " group " + std::to_string(static_cast<size_t>(group)));

	const AnimationPath projectilePath = AnimationPath::builtin("SPRITES/CPRGOGX.DEF");
	const auto projectile = renderer.loadAnimation(projectilePath, EImageBlitMode::COLORKEY);
	require(projectile && projectile->size(0) > 0, "Original CPRGOGX.DEF projectile must load forward frames");
	if(projectile->size(1) == 0)
		projectile->createFlippedGroup(0, 1);
	require(projectile->size(1) == projectile->size(0)
		&& projectile->getImage(0, 0, true) && projectile->getImage(0, 1, true),
		"CPRGOGX projectile must provide a reverse group through the runtime flip fallback");
	const auto describeDefReference = [](const ImageLocator & locator)
	{
		if(!locator.defFile)
			return std::string("<no DEF reference>");
		return locator.defFile->getOriginalName() + " (canonical " + locator.defFile->getName() + ")";
	};
	const std::string expectedDefReference = projectilePath.getOriginalName()
		+ " (canonical " + projectilePath.getName() + ")";
	const auto projectileFrame = projectile->getImageLocator(0, 0);
	require(projectileFrame.defFile.has_value() && *projectileFrame.defFile == projectilePath,
		std::string("Cabir projectile should resolve to original CPRGOGX DEF for core:") + creatureIdentifier
			+ " " + expectedDefReference + "; actual locator is " + describeDefReference(projectileFrame));
	const auto reverseProjectileFrame = projectile->getImageLocator(0, 1);
	require(reverseProjectileFrame.defFile.has_value() && *reverseProjectileFrame.defFile == projectilePath,
		std::string("Cabir reverse projectile should retain original CPRGOGX DEF for core:") + creatureIdentifier
			+ " " + expectedDefReference + "; actual locator is " + describeDefReference(reverseProjectileFrame));
	verifyCabirAdventureMap(*creature,
		master ? "NH_CabirMasterMap.def" : "NH_CabirMap.def",
		master ? "NH_CabirMasterEncounterLeft.png" : "NH_CabirEncounterLeft.png",
		master ? "NH_CabirMasterEncounterRight.png" : "NH_CabirEncounterRight.png");

	const auto battleAnimation = std::make_shared<CreatureAnimation>(descriptorPath,
		[](CreatureAnimation *, ECreatureAnimType) { return 1.0f; });
	require(battleAnimation->framesInGroup(ECreatureAnimType::DEAD) > 0,
		std::string("Runtime death pose fallback is missing for ") + descriptorName);
	std::cout << "  " << descriptorName << ": loaded distinct descriptor groups/frames"
		<< " and original CPRGOGX projectile\n";
}

void verifyCabirAnimations()
{
	verifyCabirAnimation("NH_Cabir", false);
	verifyCabirAnimation("NH_CabirMaster", true);
}

bool castingGlowValidationRequested()
{
	const char * value = std::getenv("NH_VALIDATE_CASTING_GLOWS");
	return value && std::string_view(value) == "1";
}

void mountPrivateCastingGlowAssets()
{
	if(!castingGlowValidationRequested())
		return;

	const char * overlayValue = std::getenv("NH_MAGIC_ASSET_OVERLAY_DIR");
	require(overlayValue && *overlayValue,
		"Set NH_MAGIC_ASSET_OVERLAY_DIR to the private casting-glow resource fragment for opt-in validation");
	const auto overlayRoot = std::filesystem::canonical(overlayValue);
	const auto configDirectory = overlayRoot / "config";
	const auto imagesDirectory = overlayRoot / "Mods" / "new-horizons" / "Images";
	require(std::filesystem::is_directory(configDirectory)
		&& std::filesystem::is_regular_file(configDirectory / "newHorizonsMagicAssets.json"),
		"Private casting-glow fragment must contain config/newHorizonsMagicAssets.json");
	require(std::filesystem::is_directory(imagesDirectory),
		"Private casting-glow fragment must contain Mods/new-horizons/Images");

	auto overlayFilesystem = std::make_unique<CFilesystemList>();
	overlayFilesystem->addLoader(std::make_unique<CFilesystemLoader>("CONFIG/",
		boost::filesystem::path(configDirectory.string())), false);
	overlayFilesystem->addLoader(std::make_unique<CFilesystemLoader>("SPRITES/",
		boost::filesystem::path(imagesDirectory.string())), false);
	CResourceHandler::addFilesystem("data", "nh-casting-glow-validation", std::move(overlayFilesystem));

	require(CResourceHandler::get()->existsResource(JsonPath::builtin("config/newHorizonsMagicAssets.json")),
		"Private casting-glow metadata was not mounted through the resource resolver");
}

struct CastingGlowCompositionStats
{
	size_t frames = 0;
	size_t visibleOverlayPixels = 0;
	size_t changedPixels = 0;
	size_t mirroredVisibleOverlayPixels = 0;
	size_t mirroredChangedPixels = 0;
	size_t partialAlphaBlendSamples = 0;
	size_t mirroredPartialAlphaBlendSamples = 0;
};

void verifyCastingGlowComposition(IRenderHandler & renderer, const std::shared_ptr<IImage> & sourceFrame,
		const ImageLocator & sourceLocator, const ImagePath & overlayPath,
		const std::shared_ptr<IImage> & overlay, const Point & dimensions,
		CastingGlowCompositionStats & stats, size_t frame)
{
	ImageLocator flippedSourceLocator = sourceLocator;
	flippedSourceLocator.verticalFlip = true;
	const auto flippedSource = renderer.loadImage(flippedSourceLocator);
	ImageLocator flippedOverlayLocator(overlayPath, EImageBlitMode::SIMPLE);
	flippedOverlayLocator.verticalFlip = true;
	const auto flippedOverlay = renderer.loadImage(flippedOverlayLocator);
	require(flippedSource && flippedOverlay && flippedSource->dimensions() == dimensions
		&& flippedOverlay->dimensions() == dimensions,
		"Casting-glow mirrored composition lost the native DEF canvas geometry");

	Canvas sourceCanvas(dimensions, CanvasScalingPolicy::IGNORE);
	Canvas overlayCanvas(dimensions, CanvasScalingPolicy::IGNORE);
	Canvas compositeCanvas(dimensions, CanvasScalingPolicy::IGNORE);
	Canvas flippedSourceCanvas(dimensions, CanvasScalingPolicy::IGNORE);
	Canvas flippedOverlayCanvas(dimensions, CanvasScalingPolicy::IGNORE);
	Canvas flippedCompositeCanvas(dimensions, CanvasScalingPolicy::IGNORE);
	for(Canvas * canvas : {&sourceCanvas, &overlayCanvas, &compositeCanvas,
		&flippedSourceCanvas, &flippedOverlayCanvas, &flippedCompositeCanvas})
		canvas->drawColor(Rect(Point(0, 0), dimensions), ColorRGBA(0, 0, 0, 0));

	sourceCanvas.draw(sourceFrame, Point(0, 0));
	overlayCanvas.draw(overlay, Point(0, 0));
	compositeCanvas.draw(sourceFrame, Point(0, 0));
	compositeCanvas.draw(overlay, Point(0, 0));
	flippedSourceCanvas.draw(flippedSource, Point(0, 0));
	flippedOverlayCanvas.draw(flippedOverlay, Point(0, 0));
	flippedCompositeCanvas.draw(flippedSource, Point(0, 0));
	flippedCompositeCanvas.draw(flippedOverlay, Point(0, 0));

	size_t visibleOverlayPixels = 0;
	size_t changedPixels = 0;
	size_t mirroredVisibleOverlayPixels = 0;
	size_t mirroredChangedPixels = 0;
	size_t partialAlphaBlendSamples = 0;
	size_t mirroredPartialAlphaBlendSamples = 0;
	const auto blendChannel = [](uint8_t destination, uint8_t source, uint8_t alpha)
	{
		return (static_cast<int>(source) * alpha
			+ static_cast<int>(destination) * (255 - alpha) + 127) / 255;
	};
	const auto closeEnough = [](uint8_t actual, int expected)
	{
		return std::abs(static_cast<int>(actual) - expected) <= 1;
	};
	for(int y = 0; y < dimensions.y; ++y)
	{
		for(int x = 0; x < dimensions.x; ++x)
		{
			const Point pixel(x, y);
			const Point mirroredPixel(dimensions.x - x - 1, y);
			const ColorRGBA base = sourceCanvas.getPixel(pixel);
			const ColorRGBA glow = overlayCanvas.getPixel(pixel);
			const ColorRGBA result = compositeCanvas.getPixel(pixel);
			const ColorRGBA mirroredBase = flippedSourceCanvas.getPixel(pixel);
			const ColorRGBA mirroredGlow = flippedOverlayCanvas.getPixel(pixel);
			const ColorRGBA mirroredResult = flippedCompositeCanvas.getPixel(pixel);

			require(flippedSourceCanvas.getPixel(pixel) == sourceCanvas.getPixel(mirroredPixel)
				&& mirroredGlow == overlayCanvas.getPixel(mirroredPixel),
				"Defender casting glow must mirror with the native DEF frame around the vertical axis");
			if(glow.a == 0)
				require(result == base, "Transparent casting-glow pixels must not alter the source DEF frame");
			else
			{
				++visibleOverlayPixels;
				if(result != base)
					++changedPixels;
				if(glow.a == 255)
					require(result == glow, "Opaque casting-glow pixels must replace the source at that pixel");
				else if(base.a == 255)
				{
					require(closeEnough(result.r, blendChannel(base.r, glow.r, glow.a))
						&& closeEnough(result.g, blendChannel(base.g, glow.g, glow.a))
						&& closeEnough(result.b, blendChannel(base.b, glow.b, glow.a))
						&& result.a == 255,
						"Partially transparent casting-glow pixels must alpha-blend over opaque native DEF pixels");
					++partialAlphaBlendSamples;
				}
			}
			if(mirroredGlow.a == 0)
				require(mirroredResult == mirroredBase,
					"Transparent mirrored casting-glow pixels must not alter the defender DEF frame");
			else
			{
				++mirroredVisibleOverlayPixels;
				if(mirroredResult != mirroredBase)
					++mirroredChangedPixels;
				if(mirroredGlow.a == 255)
					require(mirroredResult == mirroredGlow,
						"Opaque mirrored casting-glow pixels must replace the source at that pixel");
				else if(mirroredBase.a == 255)
				{
					require(closeEnough(mirroredResult.r,
						blendChannel(mirroredBase.r, mirroredGlow.r, mirroredGlow.a))
						&& closeEnough(mirroredResult.g,
							blendChannel(mirroredBase.g, mirroredGlow.g, mirroredGlow.a))
						&& closeEnough(mirroredResult.b,
							blendChannel(mirroredBase.b, mirroredGlow.b, mirroredGlow.a))
						&& mirroredResult.a == 255,
						"Partially transparent mirrored glow must alpha-blend over opaque native DEF pixels");
					++mirroredPartialAlphaBlendSamples;
				}
			}
		}
	}
	++stats.frames;
	stats.visibleOverlayPixels += visibleOverlayPixels;
	stats.changedPixels += changedPixels;
	stats.mirroredVisibleOverlayPixels += mirroredVisibleOverlayPixels;
	stats.mirroredChangedPixels += mirroredChangedPixels;
	stats.partialAlphaBlendSamples += partialAlphaBlendSamples;
	stats.mirroredPartialAlphaBlendSamples += mirroredPartialAlphaBlendSamples;
	std::cout << "  CH00/light/frame_" << frame << ": alpha-visible=" << visibleOverlayPixels
		<< ", changed=" << changedPixels << "; mirrored alpha-visible="
		<< mirroredVisibleOverlayPixels << ", changed=" << mirroredChangedPixels << "; partial blends="
		<< partialAlphaBlendSamples << ", mirrored=" << mirroredPartialAlphaBlendSamples << '\n';
}

void verifyCastingGlowResources(IRenderHandler & renderer)
{
	static constexpr std::array<std::string_view, 18> supportedDefs = {
		"CH00", "CH01", "CH02", "CH03", "CH04", "CH05", "CH06", "CH07", "CH08",
		"CH09", "CH010", "CH11", "CH012", "CH013", "CH014", "CH015", "CH16", "CH17"
	};
	static constexpr std::array<std::string_view, 6> supportedSchools = {
		"light", "nature", "sorcery", "havoc", "chaos", "shadow"
	};
	constexpr size_t castSpellGroup = static_cast<size_t>(EHeroAnimType::CAST_SPELL);
	constexpr size_t castSpellFrames = 8;

	const JsonPath metadataPath = JsonPath::builtin("config/newHorizonsMagicAssets.json");
	require(CResourceHandler::get()->existsResource(metadataPath),
		"New Horizons casting-glow metadata is absent from the native resource resolver");
	const JsonNode metadata(metadataPath);
	const auto & definitions = metadata["castingGlows"];
	require(definitions.isStruct() && definitions.Struct().size() == supportedDefs.size(),
		"Casting-glow metadata must declare the eighteen supported hero DEF variants");

	size_t checkedOverlayFrames = 0;
	CastingGlowCompositionStats compositionStats;
	for(size_t defIndex = 0; defIndex < supportedDefs.size(); ++defIndex)
	{
		const std::string defKey(supportedDefs[defIndex]);
		const AnimationPath defPath = AnimationPath::builtin(defKey + ".DEF");
		const auto animation = renderer.loadAnimation(defPath, EImageBlitMode::WITH_SHADOW);
		require(animation != nullptr && animation->size(castSpellGroup) == castSpellFrames,
			"Original hero DEF must provide the exact eight-frame cast group: " + defKey);

		const auto & schools = definitions[defKey];
		require(schools.isStruct() && schools.Struct().size() == supportedSchools.size(),
			"Every supported hero DEF must provide all six casting-glow schools: " + defKey);

		for(size_t frame = 0; frame < castSpellFrames; ++frame)
		{
			const auto sourceLocator = animation->getImageLocator(frame, castSpellGroup);
			const auto sourceDefKey = sourceLocator.defFile ? sourceLocator.defFile->getName() : std::string();
			std::string sourceDefName = sourceDefKey;
			if(const auto slash = sourceDefName.rfind('/'); slash != std::string::npos)
				sourceDefName.erase(0, slash + 1);
			require(sourceDefName == defPath.getName()
				&& sourceLocator.defGroup == static_cast<int>(castSpellGroup)
				&& sourceLocator.defFrame == static_cast<int>(frame),
				"Casting-glow frame must preserve the exact original DEF/group/frame: " + defKey);

			const auto sourceFrame = animation->getImage(frame, castSpellGroup, true);
			require(sourceFrame != nullptr,
				"Could not decode original DEF casting frame " + defKey + " frame " + std::to_string(frame));
			const Point nativeDimensions = sourceFrame->dimensions();
			const auto originalPixels = captureImagePixels(sourceFrame, nativeDimensions,
				"Original DEF casting frame " + defKey + " frame " + std::to_string(frame));

			for(size_t schoolIndex = 0; schoolIndex < supportedSchools.size(); ++schoolIndex)
			{
				const std::string school(supportedSchools[schoolIndex]);
				const auto & schoolDefinition = schools[school];
				require(schoolDefinition.isStruct(),
					"Missing authored casting-glow variant: " + defKey + "/" + school);
				const auto & dimensions = schoolDefinition["dimensions"];
				const auto & framePaths = schoolDefinition["frames"];
				require(dimensions.isVector() && dimensions.Vector().size() == 2
					&& dimensions.Vector()[0].isNumber() && dimensions.Vector()[1].isNumber(),
					"Casting-glow dimensions must be two numeric values: " + defKey + "/" + school);
				const double widthValue = dimensions.Vector()[0].Float();
				const double heightValue = dimensions.Vector()[1].Float();
			require(std::isfinite(widthValue) && std::isfinite(heightValue)
				&& std::floor(widthValue) == widthValue && std::floor(heightValue) == heightValue
					&& widthValue > 0 && heightValue > 0 && widthValue <= 4096 && heightValue <= 4096,
					"Casting-glow dimensions must be positive integers: " + defKey + "/" + school);
				const Point declaredDimensions(static_cast<int>(widthValue), static_cast<int>(heightValue));
				require(declaredDimensions == nativeDimensions,
					"Casting-glow size mismatch for " + defKey + "/" + school + "/frame_"
					+ std::to_string(frame) + ": manifest " + std::to_string(declaredDimensions.x) + "x"
					+ std::to_string(declaredDimensions.y) + ", native DEF " + std::to_string(nativeDimensions.x)
					+ "x" + std::to_string(nativeDimensions.y));
				require(framePaths.isVector() && framePaths.Vector().size() == castSpellFrames,
					"Casting-glow sequence must contain exactly eight frames: " + defKey + "/" + school);

				const auto & framePathNode = framePaths.Vector()[frame];
				require(framePathNode.isString() && !framePathNode.String().empty(),
					"Casting-glow frame resource path is empty: " + defKey + "/" + school);
				const ImagePath imagePath = ImagePath::fromJson(framePathNode);
				const ImagePath mountedPath = imagePath.addPrefix("SPRITES/");
				require(CResourceHandler::get()->existsResource(mountedPath),
					"Casting-glow image is not mounted: " + defKey + "/" + school + "/frame_"
					+ std::to_string(frame));
				const auto overlay = renderer.loadImage(imagePath, EImageBlitMode::SIMPLE);
				require(overlay != nullptr && overlay->dimensions() == nativeDimensions,
					"Casting-glow image geometry does not match the native DEF frame: "
					+ defKey + "/" + school + "/frame_" + std::to_string(frame));
				++checkedOverlayFrames;

				if(defIndex == 0 && schoolIndex == 0)
					verifyCastingGlowComposition(renderer, sourceFrame, sourceLocator, imagePath, overlay,
						nativeDimensions, compositionStats, frame);

				if(defIndex == 0 && frame == 0)
				{
					const auto loadedPixels = captureImagePixels(overlay, nativeDimensions,
						"Cached casting glow " + defKey + "/" + school);
					const auto repeatedLoad = renderer.loadImage(imagePath, EImageBlitMode::SIMPLE);
					require(repeatedLoad && captureImagePixels(repeatedLoad, nativeDimensions,
						"Repeated casting glow " + defKey + "/" + school) == loadedPixels,
						"Repeated native overlay load must preserve its cached pixels: " + defKey + "/" + school);
				}
			}

			require(captureImagePixels(sourceFrame, nativeDimensions,
				"Original DEF casting frame after overlay loads " + defKey + " frame " + std::to_string(frame))
				== originalPixels,
				"Loading/compositing casting glows must not mutate shared original DEF pixels: " + defKey);
		}
	}
	require(checkedOverlayFrames == supportedDefs.size() * supportedSchools.size() * castSpellFrames,
		"Native casting-glow resource check did not validate all supported frames");
	require(compositionStats.frames == castSpellFrames
		&& compositionStats.visibleOverlayPixels > 0 && compositionStats.changedPixels > 0
		&& compositionStats.mirroredVisibleOverlayPixels > 0 && compositionStats.mirroredChangedPixels > 0,
		"The eight-frame native cast overlay sequence must visibly change pixels only where alpha is visible; "
		+ std::to_string(compositionStats.changedPixels) + "/"
		+ std::to_string(compositionStats.visibleOverlayPixels) + " changed/visible, mirrored "
		+ std::to_string(compositionStats.mirroredChangedPixels) + "/"
		+ std::to_string(compositionStats.mirroredVisibleOverlayPixels) + " changed/visible; partial blends "
		+ std::to_string(compositionStats.partialAlphaBlendSamples) + ", mirrored "
		+ std::to_string(compositionStats.mirroredPartialAlphaBlendSamples));
	std::cout << "  CH00/light eight-frame cast: " << compositionStats.changedPixels << '/'
		<< compositionStats.visibleOverlayPixels << " changed/alpha-visible pixels; mirrored "
		<< compositionStats.mirroredChangedPixels << '/'
		<< compositionStats.mirroredVisibleOverlayPixels << "; partial blends "
		<< compositionStats.partialAlphaBlendSamples << ", mirrored "
		<< compositionStats.mirroredPartialAlphaBlendSamples << '\n';
	std::cout << "  Native casting glow: " << supportedDefs.size() << " DEF variants x "
		<< supportedSchools.size() << " schools x " << castSpellFrames
		<< " decoded frames; source geometry and immutability verified\n";
}

void setUpscalingFilter(const char * name)
{
	Settings filter = settings.write["video"]["upscalingFilter"];
	filter->String() = name;
	Settings renderer = settings.write["video"]["driver"];
	renderer->String() = "software";
}

void runRuntimeRegression()
{
	const char * originalDataValue = std::getenv("NH_H3_DATA_DIR");
	require(originalDataValue && *originalDataValue,
		"Set NH_H3_DATA_DIR to the installed Heroes III Data directory before running this fixture");
	const auto originalData = std::filesystem::canonical(originalDataValue);
	require(std::filesystem::is_directory(originalData)
		&& std::filesystem::is_regular_file(originalData / "H3bitmap.lod")
		&& std::filesystem::is_regular_file(originalData / "H3sprite.lod"),
		"NH_H3_DATA_DIR must contain the original H3bitmap.lod and H3sprite.lod archives");

	IsolatedProfile profile(originalData);
	require(VCMIDirs::get().userDataPath() == profile.path() / "data" / "vcmi",
		"Runtime test did not select its isolated XDG data profile");
	require(VCMIDirs::get().userConfigPath() == profile.path() / "config" / "vcmi",
		"Runtime test did not select its isolated XDG config profile");

	CBasicLogConfigurator logging(VCMIDirs::get().userLogsPath() / "academy-built-icon-runtime.log", nullptr);
	logging.configureDefault();
	struct RuntimeCleanup
	{
		CBasicLogConfigurator & logging;
		~RuntimeCleanup()
		{
			// SDL image scaling workers may read the global ENGINE; drain them before reset clears it.
			if(ENGINE)
				ENGINE->async().wait();
			ENGINE.reset();
			delete LIBRARY;
			LIBRARY = nullptr;
			CResourceHandler::destroy();
			logging.deconfigure();
		}
	} cleanup{logging};

	LIBRARY = new GameLibrary;
	LIBRARY->initializeFilesystem(false);
	mountPrivateCastingGlowAssets();
	LIBRARY->initializeLibrary();
	const auto & activeMods = LIBRARY->modh->getActiveMods();
	require(std::find(activeMods.begin(), activeMods.end(), "new-horizons") != activeMods.end(),
		"Isolated renderer test did not activate New Horizons");
	const bool outlineAlphaOnly = outlineAlphaValidationRequested();
	PaletteRemapFixture magiPaletteFixture;
	if(!outlineAlphaOnly)
	{
		verifyMagiProjectileColors();
		verifyPaletteRemapJsonValidation();
		magiPaletteFixture = makeMagiPaletteRemapFixture();
	}

	constexpr std::array<const char *, 4> upscalingFilters{{"none", "xbrz2", "xbrz3", "xbrz4"}};
	for(size_t factorIndex = 0; factorIndex < upscalingFilters.size(); ++factorIndex)
	{
		if(outlineAlphaOnly && factorIndex > 1)
			break;
		if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0)
			throw std::runtime_error(std::string("SDL dummy initialization failed: ") + SDL_GetError());
		const char * activeVideoDriver = SDL_GetCurrentVideoDriver();
		require(activeVideoDriver && std::string(activeVideoDriver) == "dummy",
			"SDL did not use the dummy video driver before GameEngine construction");

		setUpscalingFilter(upscalingFilters[factorIndex]);
		ENGINE = std::make_unique<GameEngine>();
		const int expectedScale = factorIndex == 0 ? 1 : static_cast<int>(factorIndex + 1);
		require(ENGINE->screenHandler().getScalingFactor() == expectedScale,
			"ScreenHandler did not honor requested test scaling factor");

		auto & renderer = ENGINE->renderHandler();
		renderer.onLibraryLoadingFinished(LIBRARY);
		std::cout << "SDL dummy runtime scale " << expectedScale << "x\n";
		if(outlineAlphaOnly)
		{
			if(factorIndex == 0)
				mountOutlineAlphaFixture(renderer, profile.path());
			verifyOutlineAlphaFixture(renderer, expectedScale);
		}
		else
		{
			if(factorIndex == 0)
			{
				verifyMagiPaletteAliases(renderer);
				verifyCartPopupForegrounds(renderer);
				verifyTerekSpecialtyIcons(renderer);
				const auto * plague = SpellID(SpellID::decode("new-horizons:plague")).toSpell();
				require(plague && plague->animationInfo.hit.size() == 1, "Missing Plague cast impact");
				const auto & impact = plague->animationInfo.hit.front().resourceName;
				require(impact == AnimationPath::builtin("SP05_"), "Plague must use the Disease effect");
				require(renderer.loadAnimation(impact, EImageBlitMode::COLORKEY)->size(0) > 1,
					"Plague must load a playable Disease effect from the installed game");
				if(castingGlowValidationRequested())
					verifyCastingGlowResources(renderer);
				const char * inspectionEnabled = std::getenv("VCMI_MAGI_PALETTE_INSPECTION");
				if(inspectionEnabled && std::string_view(inspectionEnabled) == "1")
				{
					const auto inspectionDirectory = magiPaletteInspection::detail::validateDestination();
					require(magiPaletteInspection::exportIfOptedIn(),
						"Opt-in original palette diagnostics unexpectedly declined export");
					exportMappedMagiPreviews(renderer, inspectionDirectory);
				}
				else
					(void)magiPaletteInspection::exportIfOptedIn();
			}
			verifyMagiPaletteRemap(renderer, magiPaletteFixture, expectedScale);

			for(const BuiltIcon & icon : academyBuiltIcons)
			{
				auto normal = renderer.loadImage(ImagePath::builtin(icon.normal), EImageBlitMode::SIMPLE);
				auto built = renderer.loadImage(ImagePath::builtin(icon.built), EImageBlitMode::SIMPLE);
				verifyDifferentPixels(normal, built, icon);
			}
			for(const AcademyPortrait & portrait : academyPortraits)
				verifyAcademyPortrait(portrait);
			if(factorIndex == 0 && cabirAnimationValidationRequested())
				verifyCabirAnimations();
		}

		// Destroying the backend releases SDL. The next iteration starts it again
		// under the same dummy environment and verifies the selected driver anew.
		// Drain image scaling before reset because worker tasks read the global ENGINE.
		ENGINE->async().wait();
		ENGINE.reset();
	}

	std::cout << (outlineAlphaOnly ? "Outline-alpha runtime regression PASS\n"
		: "Academy built-icon and creature-portrait runtime regression PASS\n");
}
}

int main()
{
	const char * originalData = std::getenv("NH_H3_DATA_DIR");
	if(!originalData || !*originalData)
	{
		std::cout << "SKIP: set NH_H3_DATA_DIR to the installed Heroes III Data directory\n";
		return 77;
	}

	try
	{
		runRuntimeRegression();
	}
	catch(const std::exception & error)
	{
		std::cerr << "Academy built-icon runtime regression FAIL: " << error.what() << '\n';
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}
