/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownSpecialization.h"
#include "CGTownInstance.h"
#include "EstatesStewardship.h"
#include "../CCreatureHandler.h"
#include <vstd/RNG.h>
#include "../GameLibrary.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/ResourceTypeHandler.h"
#include "../json/JsonNode.h"
#include "../serializer/JsonSerializeFormat.h"
#include "../mapping/CMap.h"
#include "../modding/IdentifierStorage.h"
#include "../modding/ModScope.h"
#include "../texts/CGeneralTextHandler.h"
#include "../texts/MetaString.h"

namespace newHorizonsTowns
{
namespace
{
constexpr int maximumAmount = 1000000;
constexpr int maximumWeight = 1000;
constexpr size_t maximumDefinitions = 256;

bool isIntegerInRange(const JsonNode & value, int minimum, int maximum)
{
	return value.getType() == JsonNode::JsonType::DATA_INTEGER
		&& value.Integer() >= minimum && value.Integer() <= maximum;
}

bool isIdentifier(const JsonNode & value)
{
	return value.isString() && !value.String().empty() && value.String().size() <= 128;
}

bool matchesFaction(const CGTownInstance & town, const JsonNode & definition)
{
	const auto & faction = definition["faction"];
	return faction.isNull() || faction.String() == town.getFaction()->getJsonKey();
}

int resolveTarget(const JsonNode & definition, const std::string & type, const char * key)
{
	const auto & target = definition[key].String();
	const auto id = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), type, target, true);
	if(!id || *id < 0)
		throw std::runtime_error("Unknown town specialization target " + target);
	return *id;
}

Specialization resolve(const JsonNode & definition)
{
	Specialization result;
	result.name = definition["name"].String();
	const TextIdentifier nameText(definition["nameTextId"].String());
	if(LIBRARY->generaltexth->identifierExists(nameText))
		result.name = LIBRARY->generaltexth->translateString(nameText);
	const auto amount = static_cast<int>(definition["amount"].Integer());
	const auto & effect = definition["effect"].String();
	if(effect == "governorExperience")
		result.governorExperience = amount;
	else if(effect == "resources")
	{
		result.resource = GameResID(resolveTarget(definition, GameResID::entityType(), "resource"));
		result.dailyResource = amount;
	}
	else if(effect == "creatureGrowth")
	{
		result.creature = CreatureID(resolveTarget(definition, CreatureID::entityType(), "creature"));
		result.weeklyGrowth = amount;
	}
	return result;
}

bool matchesCreatureLine(const CGTownInstance & town, const Specialization & specialization)
{
	return specialization.weeklyGrowth == 0 || vstd::contains_if(town.getTown()->creatures, [&specialization](const auto & line)
	{
		return vstd::contains(line, specialization.creature);
	});
}

std::optional<Specialization> resolveTownSpecialization(const CGTownInstance & town, const IGameSettings & settings)
{
	if(town.getSpecializationId().empty())
		return std::nullopt;
	const auto & rules = settings.getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	const auto & definition = rules["definitions"][town.getSpecializationId()];
	if(definition.isNull())
		throw std::runtime_error("Unknown town specialization " + town.getSpecializationId());
	auto result = resolve(definition);
	if(town.ID == Obj::RANDOM_TOWN)
		return result; // Check faction eligibility after the placeholder resolves.
	if(!matchesFaction(town, definition))
		throw std::runtime_error("Town specialization " + town.getSpecializationId() + " does not match the town faction");
	if(!matchesCreatureLine(town, result))
		throw std::runtime_error("Creature growth specialization " + town.getSpecializationId() + " requires a matching town dwelling");
	return result;
}

void validateDefinition(const std::string & id, const JsonNode & definition)
{
	if(id.empty() || id.size() > 128 || !definition.isStruct()
		|| !definition["name"].isString() || definition["name"].String().empty()
		|| (!definition["nameTextId"].isNull() && !isIdentifier(definition["nameTextId"]))
		|| !definition["effect"].isString()
		|| !isIntegerInRange(definition["amount"], 1, maximumAmount)
		|| (!definition["faction"].isNull() && !isIdentifier(definition["faction"]))
		|| (!definition["randomWeight"].isNull() && !isIntegerInRange(definition["randomWeight"], 0, maximumWeight)))
		throw std::runtime_error("Invalid town specialization definition " + id);

	constexpr std::array<std::string_view, 8> fields = {
		"name", "nameTextId", "effect", "amount", "faction", "randomWeight", "resource", "creature"
	};
	for(const auto & field : definition.Struct())
		if(!vstd::contains(fields, std::string_view(field.first)))
			throw std::runtime_error("Unknown town specialization field " + field.first);

	const auto & effect = definition["effect"].String();
	if(effect != "governorExperience" && effect != "resources" && effect != "creatureGrowth")
		throw std::runtime_error("Unknown effect for town specialization " + id);
	const bool producesResource = effect == "resources";
	const bool growsCreatures = effect == "creatureGrowth";
	if((producesResource && !isIdentifier(definition["resource"]))
		|| (growsCreatures && !isIdentifier(definition["creature"]))
		|| (!producesResource && definition.Struct().contains("resource"))
		|| (!growsCreatures && definition.Struct().contains("creature")))
		throw std::runtime_error("Invalid effect target for town specialization " + id);
}
}

std::string Specialization::description() const
{
	const auto formatText = [](const char * key, const char * fallback)
	{
		const TextIdentifier text("new-horizons.town.specialization.effect", key);
		return LIBRARY->generaltexth->identifierExists(text)
			? MetaString::createFromTextID(text.get()) : MetaString::createFromRawString(fallback);
	};
	MetaString text;
	if(governorExperience > 0)
	{
		text = inactiveWithoutGovernors
			? formatText("withoutGovernors", "This match has no governors, so this specialization has no effect.")
			: formatText("experience", "A serving governor earns +%d XP per day before Learning.");
		if(!inactiveWithoutGovernors)
			text.replaceNumber(governorExperience);
	}
	else if(dailyResource > 0)
	{
		text = formatText("resource", "This town produces +%d %s per day for its owner before income modifiers.");
		text.replaceNumber(dailyResource);
		text.replaceTextID(resource.toResource()->getNameTextID());
	}
	else if(weeklyGrowth > 0)
	{
		text = formatText("growth", "The %s dwelling adds +%d to weekly growth before growth modifiers. The bonus applies to its upgraded forms.");
		text.replaceNameSingular(creature);
		text.replaceNumber(weeklyGrowth);
	}
	return text.toString(LIBRARY->staticTexts());
}

std::optional<Specialization> specialization(const CGTownInstance & town)
{
	if(town.getSpecializationId().empty())
		return std::nullopt;
	auto result = resolveTownSpecialization(town, town.cb->getSettings());
	// Owner decision 2026-12-07: with Town Development off, no intrinsic
	// specialization exists. The authored id stays validated and saved.
	if(result && newHorizonsEstates::townDevelopmentPackageOff(*town.cb))
		return std::nullopt;
	if(result)
		result->inactiveWithoutGovernors = result->governorExperience > 0 && !town.cb->areGovernorsEnabled()
			&& !town.cb->getSettings().getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC);
	return result;
}

void serializeSpecializationId(JsonSerializeFormat & handler, std::string & id)
{
	const auto & value = handler.getCurrent()["specialization"];
	if(!handler.saving && !value.isNull() && !value.isString())
		throw std::runtime_error("A town specialization must be a single string ID");
	handler.serializeString("specialization", id);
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
	if(!hasSpecializedTowns(map))
		return;
	const auto settings = map.getSettings().getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	map.overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, settings);
}

void assignRandomSpecializations(CMap & map, vstd::RNG & random)
{
	const auto & settings = map.getSettings();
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

	// A match with Town Development off has no intrinsic specializations.
	if(!settings.getBoolean(EGameSettings::TOWNS_GOVERNORS)
		&& !settings.getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC))
		return;
	const int noneWeight = static_cast<int>(rules["randomNoneWeight"].Integer());
	for(auto * town : candidates)
	{
		int weight = noneWeight;
		std::vector<std::pair<std::string, int>> choices;
		for(const auto & [id, definition] : definitions)
		{
			const int chance = static_cast<int>(definition["randomWeight"].Integer());
			if(chance <= 0 || !matchesFaction(*town, definition))
				continue;
			const auto specialty = resolve(definition);
			if(matchesCreatureLine(*town, specialty))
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

void validateSpecializationRules(const JsonNode & rules, bool supported)
{
	if(!rules.isStruct())
		throw std::runtime_error("Town specialization rules must be an object");
	if(!supported && !rules.Struct().empty())
		throw std::runtime_error("Town specialization rules require save format 1186");
	for(const auto & field : rules.Struct())
		if(field.first != "randomNoneWeight" && field.first != "definitions")
			throw std::runtime_error("Unknown town specialization rule " + field.first);
	if(!rules["randomNoneWeight"].isNull() && !isIntegerInRange(rules["randomNoneWeight"], 0, maximumWeight))
		throw std::runtime_error("Invalid weight for a random town without specialization");
	const auto & definitions = rules["definitions"];
	if(definitions.isNull())
		return;
	if(!definitions.isStruct() || definitions.Struct().size() > maximumDefinitions)
		throw std::runtime_error("Invalid town specialization definitions");
	for(const auto & [id, definition] : definitions.Struct())
		validateDefinition(id, definition);
}

void validateTownSpecialization(const CGTownInstance & town, const IGameSettings & settings)
{
	resolveTownSpecialization(town, settings);
}

void validateMapSpecializations(const CMap & map, bool supported)
{
	for(const auto * town : map.getObjects<CGTownInstance>())
	{
		if(!town->getSpecializationId().empty() && !supported)
			throw std::runtime_error("Town specializations require save format 1186");
		validateTownSpecialization(*town, map.getSettings());
	}
}

void validateSpecializationOverrides(const JsonNode & overrides, bool supported)
{
	const auto & towns = overrides["towns"];
	if(towns.isStruct() && towns.Struct().contains(SPECIALIZATION_SETTING))
		validateSpecializationRules(towns[SPECIALIZATION_SETTING], supported);
}
}
