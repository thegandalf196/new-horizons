/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownSpecialization.h"
#include "CGTownInstance.h"
#include "EstatesStewardship.h"
#include "GovernorFoundry.h"
#include "../CCreatureHandler.h"
#include "../GameLibrary.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/ResourceTypeHandler.h"
#include "../entities/artifact/CArtifact.h"
#include "../entities/artifact/CArtHandler.h"
#include "../entities/faction/CTownHandler.h"
#include "../entities/hero/NewHorizonsFactionEquipmentShop.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../nativeRules/CompiledCapabilityRules.h"
#include "../json/JsonNode.h"
#include "../mapping/CMap.h"
#include "../modding/IdentifierStorage.h"
#include "../modding/ModScope.h"
#include "../serializer/JsonSerializeFormat.h"
#include "../texts/CGeneralTextHandler.h"
#include "../texts/MetaString.h"

#include <array>
#include <stdexcept>
#include <string_view>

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

int resolveTarget(const JsonNode & definition, const std::string & type, const char * key)
{
	const auto & target = definition[key].String();
	const auto id = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), type, target, true);
	if(!id || *id < 0)
		throw std::runtime_error("Unknown town specialization target " + target);
	return *id;
}

bool isLegacyEffect(const std::string & effect)
{
	return effect == "governorExperience" || effect == "resources" || effect == "creatureGrowth";
}

bool isFormat1204Effect(const std::string & effect)
{
	return effect == "marketplaceCount" || effect == "heroHireDiscount" || effect == "thievesGuildCount"
		|| effect == "constructionDiscount" || effect == "recruitDiscount" || effect == "machinePrice"
		|| effect == "visitMovement" || effect == "weeklyVisitExperience";
}

bool definitionRequiresFormat1204(const JsonNode & definition)
{
	const auto & effect = definition["effect"].String();
	if(isFormat1204Effect(effect))
		return true;
	return !definition["requiresBuilding"].isNull() || !definition["period"].isNull()
		|| !definition["slot"].isNull() || !definition["artifact"].isNull() || !definition["percent"].isNull();
}

void validateDefinition(const std::string & id, const JsonNode & definition, bool nameModeSupported)
{
	if(id.empty() || id.size() > 128 || id == SPECIALIZATION_NONE_OVERRIDE || !definition.isStruct()
		|| !definition["name"].isString() || definition["name"].String().empty()
		|| (!definition["nameTextId"].isNull() && !isIdentifier(definition["nameTextId"]))
		|| !definition["effect"].isString()
		|| (!definition["faction"].isNull() && !isIdentifier(definition["faction"]))
		|| (!definition["randomWeight"].isNull() && !isIntegerInRange(definition["randomWeight"], 0, maximumWeight)))
		throw std::runtime_error("Invalid town specialization definition " + id);

	constexpr std::array<std::string_view, 13> fields = {
		"name", "nameTextId", "effect", "amount", "percent", "faction", "randomWeight",
		"resource", "requiresBuilding", "period", "creature", "slot", "artifact"
	};
	for(const auto & field : definition.Struct())
		if(!vstd::contains(fields, std::string_view(field.first)))
			throw std::runtime_error("Unknown town specialization field " + field.first);

	if(!nameModeSupported && definitionRequiresFormat1204(definition))
		throw std::runtime_error("Extended town specialization definitions require save format 1204");

	const auto & effect = definition["effect"].String();
	if(!isLegacyEffect(effect) && !isFormat1204Effect(effect))
		throw std::runtime_error("Unknown effect for town specialization " + id);

	const bool usesPercent = effect == "heroHireDiscount" || effect == "constructionDiscount"
		|| effect == "recruitDiscount" || effect == "machinePrice" || effect == "visitMovement";
	if(usesPercent)
	{
		if(!isIntegerInRange(definition["percent"], 1, 100) || definition.Struct().contains("amount"))
			throw std::runtime_error("Invalid percent for town specialization " + id);
	}
	else if(!isIntegerInRange(definition["amount"], 1, maximumAmount) || definition.Struct().contains("percent"))
		throw std::runtime_error("Invalid amount for town specialization " + id);

	const bool producesResource = effect == "resources";
	const bool growsCreatures = effect == "creatureGrowth";
	const bool discountsMachine = effect == "machinePrice";
	if((producesResource && !isIdentifier(definition["resource"]))
		|| (growsCreatures && !isIdentifier(definition["creature"]))
		|| (discountsMachine && !isIdentifier(definition["artifact"]))
		|| (!producesResource && (definition.Struct().contains("resource")
			|| definition.Struct().contains("requiresBuilding") || definition.Struct().contains("period")))
		|| (!growsCreatures && (definition.Struct().contains("creature") || definition.Struct().contains("slot")))
		|| (!discountsMachine && definition.Struct().contains("artifact")))
		throw std::runtime_error("Invalid effect target for town specialization " + id);

	if(!definition["requiresBuilding"].isNull() && definition["requiresBuilding"].String() != "resourceSilo")
		throw std::runtime_error("Invalid requiresBuilding for town specialization " + id);
	if(!definition["period"].isNull() && definition["period"].String() != "day" && definition["period"].String() != "week")
		throw std::runtime_error("Invalid period for town specialization " + id);
	if(!definition["slot"].isNull())
	{
		const auto & slot = definition["slot"].String();
		if(slot != "core1" && slot != "core2" && slot != "core3" && slot != "elite1")
			throw std::runtime_error("Invalid growth slot for town specialization " + id);
	}
}

void validateNamesTable(const JsonNode & namesNode, const JsonNode & definitions)
{
	if(!namesNode.isStruct() || namesNode.Struct().size() > 64)
		throw std::runtime_error("Invalid town specialization names table");
	for(const auto & [factionKey, list] : namesNode.Struct())
	{
		if(factionKey.empty() || factionKey.size() > 128 || !list.isVector() || list.Vector().empty() || list.Vector().size() > 64)
			throw std::runtime_error("Invalid town specialization name list for " + factionKey);
		for(const auto & entry : list.Vector())
		{
			if(!isIdentifier(entry) || !definitions.isStruct() || !definitions.Struct().contains(entry.String()))
				throw std::runtime_error("Unknown specialization in name list for " + factionKey);
			const auto & def = definitions[entry.String()];
			if(!def["faction"].isNull() && def["faction"].String() != factionKey)
				throw std::runtime_error("Faction mismatch for " + entry.String() + " in " + factionKey);
		}
	}
}

ArtifactID resolveDisplayMachineArtifact(const CGTownInstance & town, ArtifactID baseArtifact)
{
	if(!baseArtifact.hasValue() || !town.cb || !town.getFactionID().hasValue())
		return baseArtifact;
	const auto * target = baseArtifact.toArtifact();
	if(!target || target->getWarMachine() == CreatureID::NONE)
		return baseArtifact;
	const auto * compiled = town.cb->getCompiledHeroCapabilityRules();
	const auto & rules = town.cb->getHeroCapabilityRules();
	const bool universal = compiled ? compiled->version() >= 4
		: newHorizonsHeroes::usesRules(rules) && rules["rulesetVersion"].Integer() >= 4;
	if(!universal)
		return baseArtifact;
	const auto inventory = compiled ? compiled->warMachineShopInventory(town.getFactionID())
		: newHorizonsHeroes::capabilityWarMachineShopInventory(rules, town.getFactionID());
	for(const auto candidate : inventory)
		if(const auto * entity = candidate.toArtifact(); entity && entity->getWarMachine() == target->getWarMachine())
			return candidate;
	return baseArtifact;
}

std::optional<Specialization> resolveTownSpecialization(const CGTownInstance & town, const IGameSettings & settings, bool nameModeSupported)
{
	const auto & id = town.getSpecializationId();
	if(id.empty())
		return std::nullopt;
	if(id == SPECIALIZATION_NONE_OVERRIDE)
	{
		if(!nameModeSupported)
			throw std::runtime_error("Town specialization none override requires save format 1204");
		return std::nullopt;
	}
	const auto & rules = settings.getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	const auto & definition = rules["definitions"][id];
	if(definition.isNull())
		throw std::runtime_error("Unknown town specialization " + id);
	if(!nameModeSupported && definitionRequiresFormat1204(definition))
		throw std::runtime_error("Extended town specialization " + id + " requires save format 1204");
	auto result = detail::resolveDefinition(id, definition);
	if(town.ID == Obj::RANDOM_TOWN)
		return result; // Check faction eligibility after the placeholder resolves.
	if(!detail::matchesFaction(town, definition))
		throw std::runtime_error("Town specialization " + id + " does not match the town faction");
	if(!detail::matchesCreatureLine(town, result))
		throw std::runtime_error("Creature growth specialization " + id + " requires a matching town dwelling");
	return result;
}

MetaString formatEffectText(const char * key, const char * fallback)
{
	const TextIdentifier text("new-horizons.town.specialization.effect", key);
	return LIBRARY->generaltexth->identifierExists(text)
		? MetaString::createFromTextID(text.get()) : MetaString::createFromRawString(fallback);
}
}

namespace detail
{
bool matchesFaction(const CGTownInstance & town, const JsonNode & definition)
{
	const auto & faction = definition["faction"];
	return faction.isNull() || faction.String() == town.getFaction()->getJsonKey();
}

bool matchesCreatureLine(const CGTownInstance & town, const Specialization & specialization)
{
	return specialization.weeklyGrowth == 0 || vstd::contains_if(town.getTown()->creatures, [&specialization](const auto & line)
	{
		return vstd::contains(line, specialization.creature);
	});
}

Specialization resolveDefinition(const std::string & id, const JsonNode & definition)
{
	Specialization result;
	result.id = id;
	result.name = definition["name"].String();
	const TextIdentifier nameText(definition["nameTextId"].String());
	if(LIBRARY->generaltexth->identifierExists(nameText))
		result.name = LIBRARY->generaltexth->translateString(nameText);

	const auto & effect = definition["effect"].String();
	const int amount = definition["amount"].isNull() ? 0 : static_cast<int>(definition["amount"].Integer());
	const int percent = definition["percent"].isNull() ? 0 : static_cast<int>(definition["percent"].Integer());

	if(effect == "governorExperience")
	{
		result.effect = SpecializationEffect::GOVERNOR_EXPERIENCE;
		result.governorExperience = amount;
	}
	else if(effect == "resources")
	{
		result.effect = SpecializationEffect::RESOURCES;
		result.resource = GameResID(resolveTarget(definition, GameResID::entityType(), "resource"));
		result.requiresResourceSilo = !definition["requiresBuilding"].isNull()
			&& definition["requiresBuilding"].String() == "resourceSilo";
		if(!definition["period"].isNull() && definition["period"].String() == "week")
			result.weeklyResource = amount;
		else
			result.dailyResource = amount;
	}
	else if(effect == "creatureGrowth")
	{
		result.effect = SpecializationEffect::CREATURE_GROWTH;
		result.creature = CreatureID(resolveTarget(definition, CreatureID::entityType(), "creature"));
		result.weeklyGrowth = amount;
	}
	else if(effect == "marketplaceCount")
	{
		result.effect = SpecializationEffect::MARKETPLACE_COUNT;
		result.marketplaceCount = amount;
	}
	else if(effect == "heroHireDiscount")
	{
		result.effect = SpecializationEffect::HERO_HIRE_DISCOUNT;
		result.heroHireDiscountPercent = percent;
	}
	else if(effect == "thievesGuildCount")
	{
		result.effect = SpecializationEffect::THIEVES_GUILD_COUNT;
		result.thievesGuildCount = amount;
	}
	else if(effect == "constructionDiscount")
	{
		result.effect = SpecializationEffect::CONSTRUCTION_DISCOUNT;
		result.constructionDiscountPercent = percent;
	}
	else if(effect == "recruitDiscount")
	{
		result.effect = SpecializationEffect::RECRUIT_DISCOUNT;
		result.recruitDiscountPercent = percent;
	}
	else if(effect == "machinePrice")
	{
		result.effect = SpecializationEffect::MACHINE_PRICE;
		result.machineArtifact = ArtifactID(resolveTarget(definition, ArtifactID::entityType(), "artifact"));
		result.machinePricePercent = percent;
	}
	else if(effect == "visitMovement")
	{
		result.effect = SpecializationEffect::VISIT_MOVEMENT;
		result.visitMovementPercent = percent;
	}
	else if(effect == "weeklyVisitExperience")
	{
		result.effect = SpecializationEffect::WEEKLY_VISIT_EXPERIENCE;
		result.weeklyVisitExperience = amount;
	}
	return result;
}
}

std::string Specialization::description() const
{
	MetaString text;
	switch(effect)
	{
	case SpecializationEffect::GOVERNOR_EXPERIENCE:
		text = inactiveWithoutGovernors
			? formatEffectText("withoutGovernors", "This match has no governors, so this specialization has no effect.")
			: formatEffectText("experience", "A serving governor earns +%d XP per day before Learning.");
		if(!inactiveWithoutGovernors)
			text.replaceNumber(governorExperience);
		break;
	case SpecializationEffect::RESOURCES:
		if(weeklyResource > 0)
		{
			text = requiresResourceSilo
				? formatEffectText("weeklyResourceSilo", "This town produces +%d %s on day 1 of each week while its Resource Silo is built.")
				: formatEffectText("weeklyResource", "This town produces +%d %s each week on day 1 before income modifiers.");
			text.replaceNumber(weeklyResource);
		}
		else if(requiresResourceSilo)
		{
			text = resourceSiloBuilt
				? formatEffectText("resourceSilo", "This town produces +%d %s per day while its Resource Silo is built.")
				: formatEffectText("resourceSiloInactive", "Produces +%d %s per day once this town builds its Resource Silo.");
			text.replaceNumber(dailyResource);
		}
		else
		{
			text = formatEffectText("resource", "This town produces +%d %s per day for its owner before income modifiers.");
			text.replaceNumber(dailyResource);
		}
		text.replaceTextID(resource.toResource()->getNameTextID());
		break;
	case SpecializationEffect::CREATURE_GROWTH:
		text = formatEffectText("growth", "The %s dwelling adds +%d to weekly growth before growth modifiers. The bonus applies to its upgraded forms.");
		text.replaceNameSingular(creature);
		text.replaceNumber(weeklyGrowth);
		break;
	case SpecializationEffect::MARKETPLACE_COUNT:
		text = formatEffectText("marketplaceCount", "This town's Marketplace counts as two for exchange rates while built.");
		if(!prerequisiteBuilt)
			text.appendRawString(" (Requires Marketplace.)");
		break;
	case SpecializationEffect::HERO_HIRE_DISCOUNT:
		text = formatEffectText("heroHireDiscount", "Heroes hired in this town's Tavern cost %d%% less Gold.");
		text.replaceNumber(heroHireDiscountPercent);
		if(!prerequisiteBuilt)
			text.appendRawString(" (Requires Tavern.)");
		break;
	case SpecializationEffect::THIEVES_GUILD_COUNT:
		text = formatEffectText("thievesGuildCount", "This town's Tavern counts as two for the Thieves' Guild while built.");
		if(!prerequisiteBuilt)
			text.appendRawString(" (Requires Tavern.)");
		break;
	case SpecializationEffect::CONSTRUCTION_DISCOUNT:
		text = formatEffectText("constructionDiscount", "Buildings constructed in this town cost %d%% less Gold.");
		text.replaceNumber(constructionDiscountPercent);
		break;
	case SpecializationEffect::RECRUIT_DISCOUNT:
		text = formatEffectText("recruitDiscount", "Creatures recruited in this town cost %d%% less Gold. Rare resources and War Machines are unchanged.");
		text.replaceNumber(recruitDiscountPercent);
		break;
	case SpecializationEffect::MACHINE_PRICE:
	{
		text = formatEffectText("machinePrice", "This town's Blacksmith sells %s at %d%% of base price.");
		const ArtifactID shown = machineDisplayArtifact.hasValue() ? machineDisplayArtifact : machineArtifact;
		text.replaceTextID(shown.toArtifact()->getNameTextID());
		text.replaceNumber(machinePricePercent);
		if(!prerequisiteBuilt)
			text.appendRawString(" (Requires Blacksmith.)");
		break;
	}
	case SpecializationEffect::VISIT_MOVEMENT:
		text = formatEffectText("visitMovement", "A hero who visits this town gains +%d%% maximum land Movement until the end of the week. Does not stack with Castle Stables.");
		text.replaceNumber(visitMovementPercent);
		break;
	case SpecializationEffect::WEEKLY_VISIT_EXPERIENCE:
		text = formatEffectText("weeklyVisitExperience", "Once per week, the first of your heroes to enter this town gains %d Experience (modified by Learning). A hero staying inside does not claim it.");
		text.replaceNumber(weeklyVisitExperience);
		text.appendRawString(weeklyVisitClaimed ? " Already claimed this week." : " Available this week.");
		break;
	case SpecializationEffect::NONE:
		break;
	}
	return text.toString(LIBRARY->staticTexts());
}

std::optional<Specialization> specialization(const CGTownInstance & town)
{
	if(town.getSpecializationId().empty() || town.getSpecializationId() == SPECIALIZATION_NONE_OVERRIDE)
		return std::nullopt;
	auto result = resolveTownSpecialization(town, town.cb->getSettings(), true);
	// Owner decision 2026-12-07: with Town Development off, no intrinsic
	// specialization exists. The authored id stays validated and saved.
	if(result && newHorizonsEstates::townDevelopmentPackageOff(*town.cb))
		return std::nullopt;
	if(result)
	{
		if(result->requiresResourceSilo)
			result->resourceSiloBuilt = town.hasBuilt(BuildingID::RESOURCE_SILO);
		if(result->effect == SpecializationEffect::MARKETPLACE_COUNT)
			result->prerequisiteBuilt = town.hasBuiltResourceMarketplace();
		else if(result->effect == SpecializationEffect::HERO_HIRE_DISCOUNT
			|| result->effect == SpecializationEffect::THIEVES_GUILD_COUNT)
			result->prerequisiteBuilt = town.hasBuilt(BuildingID::TAVERN);
		else if(result->effect == SpecializationEffect::MACHINE_PRICE)
		{
			result->prerequisiteBuilt = town.hasBuilt(BuildingID::BLACKSMITH);
			result->machineDisplayArtifact = resolveDisplayMachineArtifact(town, result->machineArtifact);
		}
		else if(result->effect == SpecializationEffect::WEEKLY_VISIT_EXPERIENCE)
		{
			const int32_t currentWeek = newHorizonsGovernors::foundryWeek(town.cb->getCalendar());
			result->weeklyVisitClaimed = town.getSpecializationVisitLastWeek() == currentWeek;
		}
		result->lore = detail::resolveLore(town, town.cb->getSettings().getValue(EGameSettings::TOWNS_SPECIALIZATIONS),
			result->id);
		result->inactiveWithoutGovernors = result->governorExperience > 0 && !town.cb->areGovernorsEnabled()
			&& !town.cb->getSettings().getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC);
	}
	return result;
}

bool isTownNameMode(const IGameSettings & settings)
{
	const auto & rules = settings.getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	return rules.isStruct() && rules["assignment"].isString() && rules["assignment"].String() == "townName";
}

bool rulesRequireFormat1204(const JsonNode & rules)
{
	if(!rules.isStruct())
		return false;
	if(!rules["assignment"].isNull() || !rules["names"].isNull())
		return true;
	const auto & defs = rules["definitions"];
	if(defs.isStruct())
		for(const auto & [id, def] : defs.Struct())
			if(def.isStruct() && definitionRequiresFormat1204(def))
				return true;
	return false;
}

void serializeSpecializationId(JsonSerializeFormat & handler, std::string & id)
{
	const auto & value = handler.getCurrent()["specialization"];
	if(!handler.saving && !value.isNull() && !value.isString())
		throw std::runtime_error("A town specialization must be a single string ID");
	handler.serializeString("specialization", id);
}

void validateSpecializationRules(const JsonNode & rules, bool supported, bool nameModeSupported)
{
	if(!rules.isStruct())
		throw std::runtime_error("Town specialization rules must be an object");
	if(!supported && !rules.Struct().empty())
		throw std::runtime_error("Town specialization rules require save format 1186");
	if(!nameModeSupported && rulesRequireFormat1204(rules))
		throw std::runtime_error("Town-name specialization rules require save format 1204");
	for(const auto & field : rules.Struct())
		if(field.first != "randomNoneWeight" && field.first != "definitions"
			&& field.first != "assignment" && field.first != "names")
			throw std::runtime_error("Unknown town specialization rule " + field.first);
	if(!rules["assignment"].isNull())
	{
		const auto & mode = rules["assignment"];
		if(!mode.isString() || (mode.String() != "random" && mode.String() != "townName"))
			throw std::runtime_error("Invalid town specialization assignment mode");
	}
	if(!rules["randomNoneWeight"].isNull() && !isIntegerInRange(rules["randomNoneWeight"], 0, maximumWeight))
		throw std::runtime_error("Invalid weight for a random town without specialization");
	const auto & definitions = rules["definitions"];
	if(!definitions.isNull())
	{
		if(!definitions.isStruct() || definitions.Struct().size() > maximumDefinitions)
			throw std::runtime_error("Invalid town specialization definitions");
		for(const auto & [id, definition] : definitions.Struct())
			validateDefinition(id, definition, nameModeSupported);
	}
	if(!rules["names"].isNull())
		validateNamesTable(rules["names"], definitions);
}

void validateTownSpecialization(const CGTownInstance & town, const IGameSettings & settings, bool nameModeSupported)
{
	resolveTownSpecialization(town, settings, nameModeSupported);
}

void validateMapSpecializations(const CMap & map, bool supported, bool nameModeSupported)
{
	for(const auto * town : map.getObjects<CGTownInstance>())
	{
		if(!town->getSpecializationId().empty() && !supported)
			throw std::runtime_error("Town specializations require save format 1186");
		if(!nameModeSupported && town->getSpecializationVisitLastWeek() != -1)
			throw std::runtime_error("Town specialization visit state requires save format 1204");
		validateTownSpecialization(*town, map.getSettings(), nameModeSupported);
	}
}

void validateSpecializationOverrides(const JsonNode & overrides, bool supported, bool nameModeSupported)
{
	const auto & towns = overrides["towns"];
	if(towns.isStruct() && towns.Struct().contains(SPECIALIZATION_SETTING))
		validateSpecializationRules(towns[SPECIALIZATION_SETTING], supported, nameModeSupported);
}
}
