/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "MapFormatJson.h"
#include "CMap.h"
#include "GovernorRules.h"
#include "MapFormat.h"
#include "../IGameSettings.h"
#include "../mapObjects/TownSpecialization.h"
#include "../json/JsonUtils.h"
#include "../modding/ModScope.h"
#include "../modding/ModVerificationInfo.h"
#include "../pathfinder/NewHorizonsProtectedMobility.h"
#include "../serializer/JsonDeserializer.h"
#include "../serializer/JsonSerializer.h"
#include "../texts/TextOperations.h"

const int CMapFormatJson::VERSION_MAJOR_WITH_MAGIC_OVERRIDE = 4;
const int CMapFormatJson::VERSION_MAJOR_WITH_PROTECTED_MOBILITY = 5;
const int CMapFormatJson::VERSION_MAJOR_WITH_GOVERNOR_RESEARCH = 6;
const int CMapFormatJson::VERSION_MAJOR_WITH_TOWN_SPECIALIZATIONS = 9;
const int CMapFormatJson::VERSION_MAJOR_WITH_GOVERNOR_TERRAIN_PROTOTYPES = 10;
namespace
{
constexpr int governorAdministrationMapVersion = 7;
constexpr int governorTracksMapVersion = 8;

void validateGovernorMapHeader(const JsonNode & header, int version)
{
	const bool hasGovernors = header.Struct().contains("newHorizonsGovernors");
	const bool hasRules = header.Struct().contains("newHorizonsGovernorRules");
	if(hasGovernors && (version < governorAdministrationMapVersion || !header["newHorizonsGovernors"].isBool()))
		throw std::runtime_error("Governors require a boolean map setting in map format version 7 or later");
	if(hasRules)
	{
		if(version < governorAdministrationMapVersion || !hasGovernors)
			throw std::runtime_error("Authored Governor rules require an explicit Governors selection in map format version 7 or later");
		governors::validateRules(header["newHorizonsGovernorRules"], true, version >= governorTracksMapVersion,
			version >= CMapFormatJson::VERSION_MAJOR_WITH_TOWN_SPECIALIZATIONS,
			version >= CMapFormatJson::VERSION_MAJOR_WITH_GOVERNOR_TERRAIN_PROTOTYPES,
			version >= CMapFormatJson::VERSION_MAJOR_WITH_GOVERNOR_TERRAIN_PROTOTYPES ? 2 : 0); // expansion and faction programs
	}
	if(hasGovernors && header["newHorizonsGovernors"].Bool()
		&& header["newHorizonsGovernorResearchPoc"].isBool() && header["newHorizonsGovernorResearchPoc"].Bool())
		throw std::runtime_error("A map cannot enable both Governors and the legacy research preview");
}

void readGovernorMapSettings(CMap & map, const JsonNode & header)
{
	if(header.Struct().contains("newHorizonsGovernors"))
		map.overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, header["newHorizonsGovernors"]);
	else if(header["newHorizonsGovernorResearchPoc"].isBool() && header["newHorizonsGovernorResearchPoc"].Bool())
		map.overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(false));
	if(header.Struct().contains("newHorizonsGovernorRules"))
		map.overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, header["newHorizonsGovernorRules"]);
	if(header["newHorizonsGovernors"].isBool() && header["newHorizonsGovernors"].Bool())
		map.overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
}

void writeGovernorMapSettings(const CMap & map, JsonNode & header)
{
	const bool enabled = map.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS);
	if(enabled && map.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC))
		throw std::runtime_error("A map cannot enable both Governors and the legacy research preview");
	header["newHorizonsGovernors"].Bool() = enabled;
	const auto & rules = map.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES);
	governors::validateRules(rules, true);
	const bool tracks = !rules["projectTrackVersion"].isNull() || !rules["hallIncomePercent"].isNull()
		|| !rules["hallCostPercent"].isNull();
	const bool developmentExperience = !rules["townExperienceBase"].isNull();
	const bool terrainProvisioning = !rules["terrainProvisioningVersion"].isNull();
	header["versionMajor"].Integer() = terrainProvisioning ? CMapFormatJson::VERSION_MAJOR_WITH_GOVERNOR_TERRAIN_PROTOTYPES
		: developmentExperience ? CMapFormatJson::VERSION_MAJOR_WITH_TOWN_SPECIALIZATIONS
		: tracks ? governorTracksMapVersion : governorAdministrationMapVersion;
	if(!rules.Struct().empty())
		header["newHorizonsGovernorRules"] = rules;
}
}

const int CMapFormatJson::VERSION_MAJOR = VERSION_MAJOR_WITH_GOVERNOR_TERRAIN_PROTOTYPES;
const int CMapFormatJson::VERSION_MAJOR_WITHOUT_MAGIC_OVERRIDE = 3;
const int CMapFormatJson::VERSION_MINOR = 0;

const std::string CMapFormatJson::HEADER_FILE_NAME = "header.json";

void CMapLoaderJson::readHeader(const bool complete)
{
	//do not use map field here, use only mapHeader
	JsonNode header = getFromArchive(HEADER_FILE_NAME);
	header.setModScope(ModScope::scopeGame());

	fileVersionMajor = static_cast<int>(header["versionMajor"].Integer());

	if(fileVersionMajor > VERSION_MAJOR)
	{
		logGlobal->error("Unsupported map format version: %d", fileVersionMajor);
		throw std::runtime_error("Unsupported map format version");
	}

	const bool hasMagicOverride = header.Struct().contains("newHorizonsMagic");
	if(hasMagicOverride && fileVersionMajor < VERSION_MAJOR_WITH_MAGIC_OVERRIDE)
		throw std::runtime_error("Authored New Horizons magic context requires map format version 4");
	if(hasMagicOverride && !JsonUtils::validate(header["newHorizonsMagic"], "vcmi:newHorizonsMapMagicOverride", mapName))
		throw std::runtime_error("Invalid authored New Horizons magic context shape");
	const bool hasGovernorResearch = header.Struct().contains("newHorizonsGovernorResearchPoc");
	if(hasGovernorResearch && (fileVersionMajor < VERSION_MAJOR_WITH_GOVERNOR_RESEARCH
		|| !header["newHorizonsGovernorResearchPoc"].isBool()))
		throw std::runtime_error("Governor research requires a boolean map setting in map format version 6 or later");

	validateGovernorMapHeader(header, fileVersionMajor);
	const bool hasTownSpecializations = header.Struct().contains("newHorizonsTownSpecializations");
	if(hasTownSpecializations)
	{
		if(fileVersionMajor < VERSION_MAJOR_WITH_TOWN_SPECIALIZATIONS)
			throw std::runtime_error("Authored town specialization definitions require map format version 9");
		newHorizonsTowns::validateSpecializationRules(header["newHorizonsTownSpecializations"]);
	}

	fileVersionMinor = static_cast<int>(header["versionMinor"].Integer());

	if(fileVersionMinor > VERSION_MINOR)
	{
		logGlobal->warn("Too new map format revision: %d. This map should work but some of map features may be ignored.", fileVersionMinor);
	}

	JsonDeserializer handler(mapObjectResolver.get(), header);

	// Fix TextIDs in JSON to include map name prefix before deserialization
	// Skip this when called from map editor to preserve original TextIDs without mapname prefix
	if(!runningInMapEditor)
	{
		std::string actualMapName = TextOperations::convertMapName(mapName);
		std::string mapPrefix = "map." + actualMapName + ".";
		fixStringsTextIDInJson(header, mapPrefix, false);
	}

	mapHeader->version = EMapFormat::VCMI;//todo: new version field

	//loading mods
	mapHeader->mods = ModVerificationInfo::jsonDeserializeList(header["mods"]);

	readMapLayers(handler);

	// Load translations BEFORE deserializing header so that header.name etc. can be translated
	if(header.Struct().contains("protectedAdventureMobilityTiles"))
	{
		auto tiles = newHorizonsProtectedMobility::readTiles(header["protectedAdventureMobilityTiles"],
			mapHeader->width, mapHeader->height, mapHeader->levels());
		if(!tiles.empty() && fileVersionMajor < VERSION_MAJOR_WITH_PROTECTED_MOBILITY)
			throw std::runtime_error("Protected adventure mobility tiles require map format version 5");
		if(complete)
			map->setProtectedAdventureMobilityTiles(std::move(tiles));
	}
	else if(complete)
		map->setProtectedAdventureMobilityTiles({});

	// Load translations BEFORE deserializing header so that header.name etc. can be translated
	readTranslations();

	serializeHeader(handler);

	readTriggeredEvents(handler);

	readTeams(handler);
	//TODO: check mods

	mapHeader->battleOnly = header["battleOnly"].Bool();

	readDisposedHeroes(handler);

	if(complete)
	{
		readOptions(handler);
		if(hasMagicOverride)
			map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, header["newHorizonsMagic"]);
		if(hasGovernorResearch)
			map->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, header["newHorizonsGovernorResearchPoc"]);
		readGovernorMapSettings(*map, header);
		if(hasTownSpecializations)
			map->overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS, header["newHorizonsTownSpecializations"]);
	}
}

void CMapLoaderJson::readMapLayers(JsonDeserializer & handler)
{
	auto getLevel = [](const std::string& name) -> int {
		if (name == "surface")
			return 0;
		else if (name == "underground")
			return 1;
		else if (name.rfind("level-", 0) == 0) {
			int n = std::stoi(name.substr(6));
			return n - 1;
		}
		else {
			throw std::invalid_argument("Unknown level name");
		}
	};

	{
		bool hasLevelParam;
		auto levels = handler.enterStruct("mapLevels");
		{
			auto surface = handler.enterStruct("surface");
			handler.serializeInt("height", mapHeader->height);
			handler.serializeInt("width", mapHeader->width);
			hasLevelParam = !handler.getCurrent()["layer"].isNull();
		}
		mapHeader->mapLayers.clear();
		if(hasLevelParam)
		{
			mapHeader->mapLayers.resize(levels->getCurrent().Struct().size());
			for(auto & elem : levels->getCurrent().Struct())
			{
				int level = getLevel(elem.first);
				auto levelStruct = handler.enterStruct(elem.first);
				handler.serializeId("layer", mapHeader->mapLayers.at(level));
			}
		}
		else
		{
			for(int i = 0; i < levels->getCurrent().Struct().size(); i++)
			{
				if(i == 0)
					mapHeader->mapLayers.push_back(MapLayerId::SURFACE);
				else if(i == 1)
					mapHeader->mapLayers.push_back(MapLayerId::UNDERGROUND);
				else
					mapHeader->mapLayers.push_back(MapLayerId::UNKNOWN);
			}
		}
	}
}

void CMapSaverJson::writeHeader()
{
	logGlobal->trace("Saving header");

	JsonNode header;
	JsonSerializer handler(mapObjectResolver.get(), header);

	const auto magicOverride = map->getMagicOverride();
	header["versionMajor"].Float() = magicOverride ? VERSION_MAJOR_WITH_MAGIC_OVERRIDE : VERSION_MAJOR_WITHOUT_MAGIC_OVERRIDE;
	if(!map->getProtectedAdventureMobilityTiles().empty())
	{
		map->validateProtectedAdventureMobilitySerialization(true);
		header["versionMajor"].Float() = VERSION_MAJOR_WITH_PROTECTED_MOBILITY;
		header["protectedAdventureMobilityTiles"] = newHorizonsProtectedMobility::writeTiles(map->getProtectedAdventureMobilityTiles());
	}
	if(magicOverride)
		header["newHorizonsMagic"] = *magicOverride;
	if(map->getSettings().getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC))
	{
		header["versionMajor"].Float() = VERSION_MAJOR_WITH_GOVERNOR_RESEARCH;
		header["newHorizonsGovernorResearchPoc"].Bool() = true;
	}
	writeGovernorMapSettings(*map, header);
	if(newHorizonsTowns::hasSpecializedTowns(*map))
	{
		newHorizonsTowns::validateMapSpecializations(*map, true);
		header["versionMajor"].Integer() = std::max<int64_t>(header["versionMajor"].Integer(), VERSION_MAJOR_WITH_TOWN_SPECIALIZATIONS);
		header["newHorizonsTownSpecializations"] = map->getSettings().getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	}
	header["versionMinor"].Float() = VERSION_MINOR;

	//write mods
	header["mods"] = ModVerificationInfo::jsonSerializeList(mapHeader->mods);

	auto getName = [](int level){
		if(level == 0)
			return std::string("surface");
		else if(level == 1)
			return std::string("underground");
		else
			return "level-" + std::to_string(level + 1);
	};

	JsonNode & levels = header["mapLevels"];
	for(int i = 0; i < map->levels(); i++)
	{
		auto name = getName(i);
		levels[name]["height"].Float() = mapHeader->height;
		levels[name]["width"].Float() = mapHeader->width;
		levels[name]["index"].Float() = i;
		levels[name]["layer"].String() = MapLayerId::encode(mapHeader->mapLayers.at(i));
	}

	serializeHeader(handler);

	writeTriggeredEvents(handler);

	writeTeams(handler);

	header["battleOnly"].Bool() = mapHeader->battleOnly;

	writeOptions(handler);

	writeTranslations();

	fixStringsTextIDInJson(header, "", true);

	addToArchive(header, HEADER_FILE_NAME);
}
