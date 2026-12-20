/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CMap.h"
#include "CCastleEvent.h"
#include "MapFormatJson.h"
#include "../GameLibrary.h"
#include "../entities/building/CBuilding.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapObjects/TownSpecialization.h"
#include "../modding/IdentifierStorage.h"
#include "../modding/ModScope.h"
#include "../serializer/JsonDeserializer.h"

void CGTownInstance::serializeJsonBuildings(JsonSerializeFormat & handler)
{
	auto decodeBuilding = [this](const std::string & identifier) -> si32
	{
		auto rawId = LIBRARY->identifiers()->getIdentifier(ModScope::scopeMap(), getTown()->getBuildingScope(), identifier);

		if(rawId)
			return rawId.value();
		else
			return -1;
	};

	auto encodeBuilding = [this](si32 index) -> std::string
	{
		return getTown()->buildings.at(BuildingID(index))->getJsonKey();
	};

	const auto standard = getTown()->getAllBuildings(); // All buildings are allowed by default.
	JsonSerializeFormat::LICSet buildingsLIC(standard, decodeBuilding, encodeBuilding);

	if(handler.saving)
	{
		bool customBuildings = false;

		bool hasFort = false;

		for(const BuildingID & id : forbiddenBuildings)
		{
			buildingsLIC.none.insert(id.getNum());
			customBuildings = true;
		}

		for(const BuildingID & id : builtBuildings)
		{
			if(id == BuildingID::DEFAULT)
				continue;

			const auto & building = getTown()->buildings.at(id);

			if(building->mode == CBuilding::BUILD_AUTO)
				continue;

			if(id == BuildingID::FORT)
			{
				hasFort = true;
				continue;
			}

			buildingsLIC.all.insert(id.getNum());
			customBuildings = true;
		}

		// The default marker and a Fort are the ordinary RMG starting layout.
		// An authored Fort without that marker remains an explicit custom set.
		customBuildings = customBuildings || (hasFort && !hasBuilt(BuildingID::DEFAULT));
		if(customBuildings)
		{
			if(hasFort)
				buildingsLIC.all.insert(static_cast<si32>(BuildingID::FORT));
			handler.serializeLIC("buildings", buildingsLIC);
		}
		else
			handler.serializeBool("hasFort", hasFort);
	}
	else
	{
		handler.serializeLIC("buildings", buildingsLIC);

		addBuilding(BuildingID::VILLAGE_HALL);

		if(buildingsLIC.none.empty() && buildingsLIC.all.empty())
		{
			addBuilding(BuildingID::DEFAULT);

			bool hasFort = false;
			handler.serializeBool("hasFort", hasFort);
			if(hasFort)
				addBuilding(BuildingID::FORT);
		}
		else
		{
			for(const si32 item : buildingsLIC.none)
				forbiddenBuildings.insert(BuildingID(item));
			for(const si32 item : buildingsLIC.all)
				addBuilding(BuildingID(item));
		}
	}
}

void CGTownInstance::serializeJsonOptions(JsonSerializeFormat & handler)
{
	CGObjectInstance::serializeJsonOwner(handler);
	if(!handler.saving)
		handler.serializeEnum("tightFormation", formation, NArmyFormation::names); //for old format
	CArmedInstance::serializeJsonOptions(handler);
	handler.serializeBool("customInitialGarrison", customInitialGarrison, false);
	handler.serializeString("name", nameTextId);
	newHorizonsTowns::serializeSpecializationId(handler, specializationId);

	serializeJsonBuildings(handler);

	{
		handler.serializeIdArray("possibleSpells", possibleSpells);
		handler.serializeIdArray("obligatorySpells", obligatorySpells);

		if (!handler.saving)
		{
			// Workaround for invalid spells in	loaded map
			vstd::erase(possibleSpells, SpellID());
			vstd::erase(obligatorySpells, SpellID());
		}
	}

	{
		auto eventsHandler = handler.enterArray("events");
		eventsHandler.syncSize(events, JsonNode::JsonType::DATA_VECTOR);
		eventsHandler.serializeStruct(events);
	}
	handler.serializeId("alignmentToPlayer", alignmentToPlayer, PlayerColor::NEUTRAL);
}

void CMapLoaderJson::MapObjectLoader::configure()
{
	if(nullptr == instance)
		return;

	JsonDeserializer handler(owner->mapObjectResolver.get(), configuration);

	instance->serializeJson(handler);
	if(const auto * town = dynamic_cast<const CGTownInstance *>(instance.get()); town && !town->getSpecializationId().empty())
	{
		if(owner->fileVersionMajor < VERSION_MAJOR_WITH_TOWN_SPECIALIZATIONS)
			throw std::runtime_error("Town specializations require map format version 9");
		newHorizonsTowns::validateTownSpecialization(*town, owner->map->getSettings());
	}

	//artifact instance serialization requires access to Map object, handle it here for now
	//todo: find better solution for artifact instance serialization

	if(auto art = std::dynamic_pointer_cast<CGArtifact>(instance))
	{
		ArtifactID artID = ArtifactID::NONE;
		SpellID spellID = SpellID::NONE;

		if(art->ID == Obj::SPELL_SCROLL)
		{
			auto spellIdentifier = configuration["options"]["spell"].String();
			auto rawId = LIBRARY->identifiers()->getIdentifier(ModScope::scopeMap(), "spell", spellIdentifier);
			if(rawId)
				spellID = rawId.value();
			else
				spellID = 0;
			artID = ArtifactID::SPELL_SCROLL;
		}
		else if (art->ID == Obj::ARTIFACT)
		{
			//specific artifact
			artID = art->getArtifactType();
		}

		if (art->ID == Obj::SPELL_SCROLL || art->ID == Obj::ARTIFACT)
			art->setArtifactInstance(owner->map->createArtifact(artID, spellID.getNum()));
	}

	if(auto hero = std::dynamic_pointer_cast<CGHeroInstance>(instance))
	{
		auto o = handler.enterStruct("options");
		hero->serializeJsonArtifacts(handler, "artifacts", owner->map);
	}
}
