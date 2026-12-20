/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownSpecialization.h"
#include "CGTownInstance.h"
#include "../GameLibrary.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/faction/CTown.h"
#include "../entities/faction/CTownHandler.h"
#include "../json/JsonNode.h"
#include "../mapping/CMap.h"
#include "../texts/CGeneralTextHandler.h"
#include "../texts/TextIdentifier.h"

#include <vstd/RNG.h>
#include <boost/algorithm/string/case_conv.hpp>

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace newHorizonsTowns
{
namespace
{
struct NameMatch
{
	FactionID faction;
	int index = -1;
};

std::optional<NameMatch> matchByRandomNameTextId(const std::string & textId)
{
	if(textId.empty())
		return std::nullopt;
	for(const auto & faction : LIBRARY->townh->getDefaultAllowed())
	{
		const auto * townType = faction.toFaction()->town.get();
		if(!townType)
			continue;
		const int count = townType->getRandomNamesCount();
		for(int i = 0; i < count; ++i)
			if(townType->getRandomNameTextID(i) == textId)
				return NameMatch{faction, i};
	}
	return std::nullopt;
}

std::optional<NameMatch> matchByAuthoredName(const CGTownInstance & town, const std::string & authoredLower)
{
	if(authoredLower.empty())
		return std::nullopt;
	auto scanFaction = [&](FactionID faction) -> std::optional<NameMatch>
	{
		const auto * townType = faction.toFaction()->town.get();
		if(!townType)
			return std::nullopt;
		const int count = townType->getRandomNamesCount();
		for(int i = 0; i < count; ++i)
		{
			const auto candidate = boost::algorithm::to_lower_copy(
				townType->getAuthoredRandomName(i));
			if(candidate == authoredLower)
				return NameMatch{faction, i};
		}
		return std::nullopt;
	};
	if(town.getFactionID().hasValue())
		if(auto own = scanFaction(town.getFactionID()))
			return own;
	for(const auto & faction : LIBRARY->townh->getDefaultAllowed())
		if(faction != town.getFactionID())
			if(auto other = scanFaction(faction))
				return other;
	return std::nullopt;
}

std::optional<NameMatch> resolveTownNameMatch(const CGTownInstance & town, const CMap * map = nullptr)
{
	const std::string textId = town.getNameTextID();
	if(textId.empty())
		return std::nullopt;
	if(auto direct = matchByRandomNameTextId(textId))
		return direct;
	const CMapHeader * header = map ? static_cast<const CMapHeader *>(map)
		: (town.cb ? town.cb->getMapHeader() : nullptr);
	if(header)
	{
		// VMAP registers the author's base catalog here before applying display-language overrides.
		// Multiple complete catalogs use the same deterministic size ordering as the map reader.
		const JsonNode * base = nullptr;
		for(const auto & [language, catalog] : header->translations.Struct())
			if(catalog.isStruct() && catalog[textId].isString()
				&& (!base || catalog.Struct().size() > base->Struct().size()))
				base = &catalog;
		if(base)
			return matchByAuthoredName(town, boost::algorithm::to_lower_copy((*base)[textId].String()));
	}
	return matchByAuthoredName(town, boost::algorithm::to_lower_copy(textId));
}

TextIdentifier loreSourceKey(const CGTownInstance & town)
{
	// VMAP authored keys are prefixed with "map". This separate namespace is reserved for captured lore references.
	return TextIdentifier("new-horizons", "townLoreSource", std::to_string(town.id.getNum()));
}

std::string translateForTownFaction(const CGTownInstance & town, const JsonNode & rules, const std::string & specId)
{
	const auto & definitions = rules["definitions"];
	const auto & def = definitions[specId];
	if(def.isNull())
		return {};
	if(detail::matchesFaction(town, def))
		return specId;
	const auto & slotNode = def["slot"];
	if(!slotNode.isString() || slotNode.String().empty())
		return {};
	const std::string targetFaction = town.getFaction()->getJsonKey();
	for(const auto & [candidateId, candidateDef] : definitions.Struct())
		if(!candidateDef["faction"].isNull() && candidateDef["faction"].String() == targetFaction
			&& candidateDef["slot"].isString() && candidateDef["slot"].String() == slotNode.String())
			return candidateId;
	return {};
}

std::string loreForFactionIndex(FactionID faction, int index)
{
	if(!faction.hasValue() || index < 0)
		return {};
	// Faction JSON keys use "core:castle"; lore keys use the bare faction identifier ("castle").
	const auto & jsonKey = faction.toFaction()->getJsonKey();
	const auto colon = jsonKey.find(':');
	const std::string shortFaction = colon == std::string::npos ? jsonKey : jsonKey.substr(colon + 1);
	const TextIdentifier textId("new-horizons.town.specialization.lore." + shortFaction + "." + std::to_string(index));
	if(LIBRARY->generaltexth->identifierExists(textId))
		return LIBRARY->generaltexth->translateString(textId);
	return {};
}

bool townDevelopmentOn(const IGameSettings & settings)
{
	return settings.getBoolean(EGameSettings::TOWNS_GOVERNORS)
		|| settings.getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC);
}
}

namespace detail
{
std::string resolveLore(const CGTownInstance & town, const JsonNode & rules, const std::string & id)
{
	if(!rules.isStruct() || !rules["names"].isStruct())
		return {};
	const auto & namesNode = rules["names"];
	const auto * header = town.cb ? town.cb->getMapHeader() : nullptr;
	const auto key = loreSourceKey(town);
	const auto match = header && header->texts->identifierExists(key)
		? matchByRandomNameTextId(header->texts->translateString(key))
		: resolveTownNameMatch(town);
	if(match)
	{
		const auto & list = namesNode[match->faction.toFaction()->getJsonKey()];
		if(list.isVector() && match->index >= 0 && static_cast<size_t>(match->index) < list.Vector().size())
		{
			const std::string & nameSpec = list.Vector()[match->index].String();
			if(nameSpec == id || translateForTownFaction(town, rules, nameSpec) == id)
				if(auto text = loreForFactionIndex(match->faction, match->index); !text.empty())
					return text;
		}
	}
	// Fallback after player rename: each faction assigns every specialization ID to at most one name.
	if(town.getFactionID().hasValue())
	{
		const auto & list = namesNode[town.getFaction()->getJsonKey()];
		if(list.isVector())
			for(size_t i = 0; i < list.Vector().size(); ++i)
				if(list.Vector()[i].isString() && list.Vector()[i].String() == id)
					return loreForFactionIndex(town.getFactionID(), static_cast<int>(i));
	}
	return {};
}
}

void retainLoreBeforeRename(CMap & map, const CGTownInstance & town)
{
	if(town.getSpecializationId().empty() || town.getSpecializationId() == SPECIALIZATION_NONE_OVERRIDE)
		return;
	const auto key = loreSourceKey(town);
	if(!map.texts->identifierExists(key))
		if(const auto match = resolveTownNameMatch(town, &map))
		{
			const auto original = match->faction.toFaction()->town->getRandomNameTextID(match->index);
			map.texts->registerString("map", key, original);
		}
}

bool hasSpecializedTowns(const CMap & map)
{
	return vstd::contains_if(map.getObjects<CGTownInstance>(), [](const auto * town)
	{
		return !town->getSpecializationId().empty();
	});
}

void captureSpecializations(CMap & map)
{
	const bool nameMode = isTownNameMode(map.getSettings()) && townDevelopmentOn(map.getSettings());
	if(!nameMode && !hasSpecializedTowns(map))
		return;
	const auto settings = map.getSettings().getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	map.overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, settings);
}

void initTownNamesAndSpecializations(CMap & map, vstd::RNG & random)
{
	std::map<FactionID, std::vector<int>> availableNames;
	for(const auto & faction : LIBRARY->townh->getDefaultAllowed())
	{
		std::vector<int> potentialNames;
		const int count = faction.toFaction()->town->getRandomNamesCount();
		if(count > 0)
		{
			potentialNames.reserve(count);
			for(int i = 0; i < count; ++i)
				potentialNames.push_back(i);
			availableNames[faction] = std::move(potentialNames);
		}
	}

	for(const auto & townID : map.getAllTowns())
	{
		auto * town = dynamic_cast<CGTownInstance *>(map.getObject(townID));
		if(!town || !town->getNameTextID().empty())
			continue;
		FactionID faction = town->getFactionID();
		if(availableNames.empty())
		{
			logGlobal->warn("Failed to find available name for a random town!");
			town->setNameTextId("core.genrltxt.508");
			continue;
		}
		if(!availableNames.count(faction))
			faction = RandomGeneratorUtil::nextItem(availableNames, random)->first;
		auto nameIt = RandomGeneratorUtil::nextItem(availableNames[faction], random);
		town->setNameTextId(faction.toFaction()->town->getRandomNameTextID(*nameIt));
		availableNames[faction].erase(nameIt);
		if(availableNames[faction].empty())
			availableNames.erase(faction);
	}

	assignTownNameSpecializations(map);
	captureSpecializations(map);
}

void assignTownNameSpecializations(CMap & map)
{
	const auto & settings = map.getSettings();
	if(!isTownNameMode(settings) || !townDevelopmentOn(settings))
		return;
	const auto & rules = settings.getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	const auto & namesNode = rules["names"];
	if(!namesNode.isStruct())
		return;

	for(auto * town : map.getObjects<CGTownInstance>())
	{
		if(!town || town->ID != Obj::TOWN || !town->getSpecializationId().empty())
			continue;
		const auto match = resolveTownNameMatch(*town, &map);
		if(!match)
			continue;
		const auto & list = namesNode[match->faction.toFaction()->getJsonKey()];
		if(!list.isVector() || match->index < 0 || static_cast<size_t>(match->index) >= list.Vector().size())
			continue;
		const std::string assigned = translateForTownFaction(*town, rules, list.Vector()[match->index].String());
		if(!assigned.empty())
			town->setSpecializationId(assigned);
	}
}

void assignRandomSpecializations(CMap & map, vstd::RNG & random)
{
	const auto & settings = map.getSettings();
	if(isTownNameMode(settings) || !townDevelopmentOn(settings))
		return;
	const auto & rules = settings.getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	const auto & definitions = rules["definitions"].Struct();
	if(definitions.empty())
		return;

	auto candidates = map.getObjects<CGTownInstance>();
	vstd::erase_if(candidates, [](const auto * town)
	{
		return town->ID != Obj::TOWN || town->getOwner() != PlayerColor::NEUTRAL || !town->getSpecializationId().empty();
	});
	// Parallel zone placement can assign object IDs in a different order.
	std::sort(candidates.begin(), candidates.end(), [](const auto * lhs, const auto * rhs)
	{
		return lhs->anchorPos() < rhs->anchorPos();
	});

	const int noneWeight = static_cast<int>(rules["randomNoneWeight"].Integer());
	for(auto * town : candidates)
	{
		int weight = noneWeight;
		std::vector<std::pair<std::string, int>> choices;
		for(const auto & [id, definition] : definitions)
		{
			const int chance = static_cast<int>(definition["randomWeight"].Integer());
			if(chance <= 0 || !detail::matchesFaction(*town, definition))
				continue;
			const auto specialty = detail::resolveDefinition(id, definition);
			if(detail::matchesCreatureLine(*town, specialty))
			{
				weight += chance;
				choices.emplace_back(id, weight);
			}
		}
		if(choices.empty())
			continue;
		const auto roll = random.nextInt(weight - 1);
		if(roll < noneWeight)
			continue;
		const auto selected = std::find_if(choices.begin(), choices.end(), [roll](const auto & choice)
		{
			return roll < choice.second;
		});
		town->setSpecializationId(selected->first);
	}
}
}
