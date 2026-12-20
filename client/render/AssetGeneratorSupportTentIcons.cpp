/*
 * Faction First Aid Tent icons, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "StdInc.h"
#include "AssetGenerator.h"
#include "SupportTentIconArt.h"
#include "../GameEngine.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"
#include "IRenderHandler.h"
#include "CDefFile.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/entities/faction/CFaction.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/json/JsonNode.h"
#include <mutex>

namespace
{
using supportTentArt::Pixels;
using supportTentIconArt::FlagBox;

constexpr int TENT_ARTIFACT_FRAME = 6;
constexpr int TENT_PORTRAIT_FRAME = 149;
constexpr double CONTESTED_SCENERY = 0.35;

struct IconRecipe
{
	std::vector<std::array<int, 2>> portraitPolygon;
	FlagBox portraitPole;
	FlagBox portraitFlag;
	FlagBox smallFlag;
	FlagBox inventoryFlag;
	std::array<int, 2> inventoryTentSeed{};
	std::map<std::string, std::array<double, 3>> backdropFraming; // faction -> scale, left, top of its creature background
	std::map<std::string, supportTentArt::FactionRecipe> factions;
	bool valid = false;
};

FlagBox readBox(const JsonNode & node)
{
	const auto & v = node.Vector();
	if(v.size() != 4)
		throw std::runtime_error("Support Tent icon box must be [left, top, width, height]");
	return {static_cast<int>(v[0].Integer()), static_cast<int>(v[1].Integer()), static_cast<int>(v[2].Integer()), static_cast<int>(v[3].Integer())};
}

const IconRecipe & iconRecipe()
{
	static std::once_flag once;
	static IconRecipe recipe;
	std::call_once(once, []()
	{
		const JsonPath path = JsonPath::builtin("config/newHorizonsSupportTents.json");
		if(!CResourceHandler::get()->existsResource(path))
			return;
		try
		{
			const JsonNode config(path);
			const auto & icons = config["icons"];
			for(const auto & point : icons["portraitPolygon"].Vector())
				recipe.portraitPolygon.push_back({static_cast<int>(point.Vector().at(0).Integer()), static_cast<int>(point.Vector().at(1).Integer())});
			recipe.portraitPole = readBox(icons["portraitPole"]);
			recipe.portraitFlag = readBox(icons["portraitFlag"]);
			recipe.smallFlag = readBox(icons["smallFlag"]);
			recipe.inventoryFlag = readBox(icons["inventoryFlag"]);
			const auto & seed = icons["inventoryTentSeed"].Vector();
			if(seed.size() != 2)
				throw std::runtime_error("Support Tent inventory seed must be [x, y]");
			recipe.inventoryTentSeed = {static_cast<int>(seed[0].Integer()), static_cast<int>(seed[1].Integer())};
			for(const auto & [faction, node] : icons["portraitBackdropFraming"].Struct())
			{
				const auto & framing = node.Vector();
				if(framing.size() != 3 || framing[0].Float() <= 0)
					throw std::runtime_error("Support Tent portrait backdrop framing must be [scale > 0, left, top]");
				recipe.backdropFraming[faction] = {framing[0].Float(), framing[1].Float(), framing[2].Float()};
			}
			for(const auto & [faction, node] : config["factions"].Struct())
				recipe.factions[faction] = supportTentArt::Recipe::factionFromJson(node);
			recipe.valid = true;
		}
		catch(const std::exception & error)
		{
			logGlobal->error("Faction Tent icon recipe rejected; plain Tent icons are used: %s", error.what());
			recipe.factions.clear();
		}
	});
	return recipe;
}

std::optional<Pixels> loadDefFrame(const char * def, int frame)
{
	const AnimationPath animation = AnimationPath::builtin(def);
	const AnimationPath original = animation.addPrefix("SPRITES/");
	if(!CResourceHandler::get()->existsResource(original) || !CDefFile(original).hasFrame(frame, 0))
		return std::nullopt;
	ImageLocator locator(animation, frame, 0, EImageBlitMode::COLORKEY);
	locator.originalDefFrame = true;
	locator.scalingFactor = 1;
	const auto image = ENGINE->renderHandler().loadImage(locator);
	if(!image)
		return std::nullopt;
	return AssetGenerator::readPixels(image);
}

std::optional<Pixels> loadPicture(const std::string & path)
{
	if(path.empty())
		return std::nullopt;
	const ImagePath image = ImagePath::builtin(path);
	const auto * resources = CResourceHandler::get();
	if(!resources->existsResource(image.addPrefix("SPRITES/")) && !resources->existsResource(image.addPrefix("DATA/"))
		&& !resources->existsResource(image))
		return std::nullopt;
	ImageLocator locator(image, EImageBlitMode::SIMPLE);
	locator.scalingFactor = 1;
	const auto loaded = ENGINE->renderHandler().loadImage(locator);
	if(!loaded)
		return std::nullopt;
	return AssetGenerator::readPixels(loaded);
}

/// Scenery shared by the neutral creature portraits, including the original Tent's: only used to tell the Tent
/// from its own backdrop in the stock portrait, never shown.
std::optional<Pixels> neutralScenery(const Point & size)
{
	std::vector<Pixels> portraits;
	LIBRARY->creatures()->forEach([&](const Creature * creature, bool &)
	{
		const auto * full = dynamic_cast<const CCreature *>(creature);
		if(!full || full->special || creature->getFactionID() != FactionID::NEUTRAL)
			return;
		if(auto portrait = loadDefFrame("TWCRPORT", creature->getIconIndex()); portrait && portrait->width == size.x && portrait->height == size.y)
			portraits.push_back(std::move(*portrait));
	});
	if(portraits.size() < 3)
		return std::nullopt;
	std::vector<double> support;
	auto scenery = supportTentIconArt::consensusBackdrop(portraits, support);
	std::vector<uint8_t> contested(support.size(), 0);
	for(size_t i = 0; i < support.size(); ++i)
		contested[i] = support[i] < CONTESTED_SCENERY;
	supportTentIconArt::mirrorFill(scenery, contested);
	return scenery;
}

/// The faction's own stock creature background (the creature window's), scaled and cropped once to the portrait,
/// framed like the faction's creature portraits frame the same scene.
std::optional<Pixels> stockBackdrop(FactionID faction, const Point & size, const std::array<double, 3> & framing)
{
	if(faction.getNum() < 0)
		return std::nullopt;
	const auto picture = loadPicture(faction.toFaction()->creatureBg130.getOriginalName());
	if(!picture)
		return std::nullopt;
	auto crop = supportTentIconArt::framedCrop(*picture, framing[0], static_cast<int>(framing[1]), static_cast<int>(framing[2]), size.x, size.y);
	if(crop.width != size.x || crop.height != size.y)
		return std::nullopt;
	return crop;
}

FactionID factionNamed(const std::string & name)
{
	static const std::map<std::string, FactionID> factions{
		{"castle", FactionID::CASTLE}, {"rampart", FactionID::RAMPART}, {"tower", FactionID::TOWER},
		{"inferno", FactionID::INFERNO}, {"necropolis", FactionID::NECROPOLIS}, {"dungeon", FactionID::DUNGEON},
		{"stronghold", FactionID::STRONGHOLD}, {"fortress", FactionID::FORTRESS}, {"conflux", FactionID::CONFLUX}};
	const auto found = factions.find(name);
	return found == factions.end() ? FactionID::NONE : found->second;
}
}

AssetGenerator::CanvasPtr AssetGenerator::createSupportTentPortrait(const std::string & faction) const
{
	const auto plain = loadDefFrame("TWCRPORT", TENT_PORTRAIT_FRAME);
	if(!plain)
		return nullptr;
	const auto & recipe = iconRecipe();
	const auto palette = recipe.factions.find(faction);
	if(!recipe.valid || palette == recipe.factions.end())
		return copyPixels(*plain);
	const Point size(plain->width, plain->height);
	const auto neutral = neutralScenery(size);
	const auto framing = recipe.backdropFraming.find(faction);
	// The backdrop is the faction's stock creature background alone; no scenery is rebuilt or invented.
	const auto backdrop = framing == recipe.backdropFraming.end() ? std::nullopt : stockBackdrop(factionNamed(faction), size, framing->second);
	if(!neutral || !backdrop)
		return copyPixels(*plain);

	const auto mask = supportTentIconArt::tentSilhouette(*plain, *neutral, recipe.portraitPolygon, recipe.portraitPole);
	Pixels tent = *plain;
	supportTentIconArt::recolourTent(tent, mask, palette->second);
	// The Tent is composited last: no scenery fill ever touches its pixels.
	auto result = supportTentIconArt::composite(*backdrop, tent, mask);
	supportTentIconArt::paintIconFlag(result, recipe.portraitFlag, palette->second, nullptr);
	return copyPixels(result);
}

AssetGenerator::CanvasPtr AssetGenerator::createSupportTentIcon(const std::string & faction, bool small) const
{
	auto icon = small ? loadDefFrame("CPRSMALL", TENT_PORTRAIT_FRAME) : loadDefFrame("ARTIFACT", TENT_ARTIFACT_FRAME);
	if(!icon)
		return nullptr;
	const auto & recipe = iconRecipe();
	const auto palette = recipe.factions.find(faction);
	if(!recipe.valid || palette == recipe.factions.end())
		return copyPixels(*icon);
	// Like every other creature and artifact icon at these sizes, the Tent stays transparent-backed.
	const Pixels stock = *icon;
	std::vector<uint8_t> body(static_cast<size_t>(icon->width) * icon->height, 0);
	if(small)
	{
		for(int y = 0; y < icon->height; ++y)
			for(int x = 0; x < icon->width; ++x)
				body[static_cast<size_t>(y) * icon->width + x] = icon->at(x, y)[3] > 0;
	}
	else
	{
		// The inventory icon keeps its gold caduceus; its warm-toned Tent takes the battle Tent's cloth.
		body = supportTentIconArt::connectedBody(*icon, recipe.inventoryTentSeed[0], recipe.inventoryTentSeed[1]);
		supportTentIconArt::neutraliseCloth(*icon, body);
	}
	supportTentIconArt::recolourTent(*icon, body, palette->second);
	// The inventory icon flies its own stock banner; the small icon has none, so it gets a plain flag.
	supportTentIconArt::paintIconFlag(*icon, small ? recipe.smallFlag : recipe.inventoryFlag, palette->second, small ? nullptr : &stock);
	return copyPixels(*icon);
}
