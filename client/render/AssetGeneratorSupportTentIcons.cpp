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
	std::map<std::string, std::string> portraitBackdrops; // faction -> our own backdrop image
	std::map<std::string, std::array<double, 3>> sceneryAlignment; // faction -> creature background scale, x, y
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
			for(const auto & [faction, image] : icons["portraitBackdrops"].Struct())
				recipe.portraitBackdrops[faction] = image.String();
			for(const auto & [faction, node] : icons["sceneryAlignment"].Struct())
				recipe.sceneryAlignment[faction] = {node.Vector().at(0).Float(), node.Vector().at(1).Float(), node.Vector().at(2).Float()};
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

/// Scenery shared by one faction's ordinary creature portraits; contested pixels come from the
/// faction's clean creature background at the recipe alignment, else from the neighbouring scenery.
std::optional<Pixels> factionScenery(FactionID faction, const Point & size, const std::optional<std::array<double, 3>> & alignment)
{
	std::vector<Pixels> portraits;
	LIBRARY->creatures()->forEach([&](const Creature * creature, bool &)
	{
		const auto * full = dynamic_cast<const CCreature *>(creature);
		if(!full || full->special || creature->getFactionID() != faction)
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
	const CFaction * full = faction.getNum() >= 0 ? faction.toFaction() : nullptr;
	std::optional<Pixels> clean = (alignment && full) ? loadPicture(full->creatureBg130.getOriginalName()) : std::nullopt;
	if(!clean)
	{
		supportTentIconArt::mirrorFill(scenery, contested);
		return scenery;
	}
	const auto aligned = supportTentIconArt::scaledCrop(*clean, (*alignment)[0], static_cast<int>((*alignment)[1]),
		static_cast<int>((*alignment)[2]), size.x, size.y);
	for(int y = 0; y < size.y; ++y)
		for(int x = 0; x < size.x; ++x)
			if(contested[static_cast<size_t>(y) * size.x + x])
				std::copy_n(aligned.at(x, y), 3, scenery.at(x, y));
	return scenery;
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
	const auto neutral = factionScenery(FactionID::NEUTRAL, size, std::nullopt);
	std::optional<Pixels> backdrop;
	if(const auto own = recipe.portraitBackdrops.find(faction); own != recipe.portraitBackdrops.end())
		backdrop = loadPicture(own->second);
	else
	{
		const auto alignment = recipe.sceneryAlignment.find(faction);
		backdrop = factionScenery(factionNamed(faction), size, alignment == recipe.sceneryAlignment.end()
			? std::nullopt : std::optional<std::array<double, 3>>(alignment->second));
	}
	if(!neutral || !backdrop || backdrop->width != size.x || backdrop->height != size.y)
		return copyPixels(*plain);

	const auto mask = supportTentIconArt::tentSilhouette(*plain, *neutral, recipe.portraitPolygon, recipe.portraitPole);
	Pixels tent = *plain;
	supportTentIconArt::recolourTent(tent, mask, palette->second);
	// The Tent is composited last: no scenery fill ever touches its pixels.
	auto result = supportTentIconArt::composite(*backdrop, tent, mask);
	supportTentIconArt::paintIconFlag(result, recipe.portraitFlag, palette->second, loadPicture(palette->second.emblem));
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
	supportTentIconArt::paintIconFlag(*icon, small ? recipe.smallFlag : recipe.inventoryFlag, palette->second,
		loadPicture(palette->second.emblem));
	return copyPixels(*icon);
}
