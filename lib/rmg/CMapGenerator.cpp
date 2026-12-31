/*
 * CMapGenerator.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CMapGenerator.h"

#include "../mapping/CMap.h"
#include "../mapObjects/TownSpecialization.h"
#include "../mapObjects/GovernorsMatchOption.h"
#include "../mapping/MapFormat.h"
#include "../GameLibrary.h"
#include "../texts/CGeneralTextHandler.h"
#include "../CRandomGenerator.h"
#include "../entities/artifact/CArtHandler.h"
#include "../entities/artifact/RandomArtifactPool.h"
#include "../IGameSettings.h"
#include "../entities/faction/CTownHandler.h"
#include "../entities/faction/CFaction.h"
#include "../entities/hero/CHero.h"
#include "../mapObjectConstructors/AObjectTypeHandler.h"
#include "../mapObjectConstructors/CObjectClassesHandler.h"
#include "../mapping/CMapEditManager.h"
#include "../constants/StringConstants.h"
#include "../filesystem/Filesystem.h"
#include "CZonePlacer.h"
#include "CRoadRandomizer.h"
#include "TileInfo.h"
#include "Zone.h"
#include "Functions.h"
#include "RmgMap.h"
#include "SealedLands.h"
#include "modificators/ObjectManager.h"
#include "modificators/TreasurePlacer.h"
#include "modificators/RoadPlacer.h"

#include <vstd/RNG.h>
#include <vcmi/HeroTypeService.h>

#include <tbb/global_control.h>
#include <tbb/task_arena.h>
#include <tbb/task_group.h>

CMapGenerator::CMapGenerator(CMapGenOptions& mapGenOptions, IGameInfoCallback * cb, int RandomSeed) :
	mapGenOptions(mapGenOptions), randomSeed(RandomSeed), callback(cb),
	monolithIndex(0),
	rand(std::make_unique<CRandomGenerator>(RandomSeed))
{
	loadConfig();
	mapGenOptions.finalize(*rand);
	map = std::make_unique<RmgMap>(mapGenOptions, cb);
	placer = std::make_shared<CZonePlacer>(*map, config.zonePlacement);
}

int CMapGenerator::getRandomSeed() const
{
	return randomSeed;
}

void CMapGenerator::loadConfig()
{
	JsonNode randomMapJson(JsonPath::builtin("config/randomMap.json"));

	config.shipyardGuard = randomMapJson["waterZone"]["shipyard"]["value"].Integer();
	for(auto & treasure : randomMapJson["waterZone"]["treasure"].Vector())
	{
		config.waterTreasure.emplace_back(treasure["min"].Integer(), treasure["max"].Integer(), treasure["density"].Integer());
	}
	config.mineExtraResources = randomMapJson["mines"]["extraResourcesLimit"].Integer();
	config.minGuardStrength = randomMapJson["minGuardStrength"].Integer();
	config.defaultRoadType = randomMapJson["defaultRoadType"].String();
	config.secondaryRoadType = randomMapJson["secondaryRoadType"].String();
	config.treasureValueLimit = randomMapJson["treasureValueLimit"].Integer();
	for(auto & i : randomMapJson["prisons"]["experience"].Vector())
		config.prisonExperience.push_back(i.Integer());
	for(auto & i : randomMapJson["prisons"]["value"].Vector())
		config.prisonValues.push_back(i.Integer());
	for(auto & i : randomMapJson["scrolls"]["value"].Vector())
		config.scrollValues.push_back(i.Integer());
	for(auto & i : randomMapJson["pandoras"]["creaturesValue"].Vector())
		config.pandoraCreatureValues.push_back(i.Integer());
	for(auto & i : randomMapJson["quests"]["value"].Vector())
		config.questValues.push_back(i.Integer());
	for(auto & i : randomMapJson["quests"]["rewardValue"].Vector())
		config.questRewardValues.push_back(i.Integer());
	config.seerHutValue = randomMapJson["quests"]["seerHutValue"].Integer();
	logGlobal->info("Seer Hut value: %d", config.seerHutValue);
	config.pandoraMultiplierGold = randomMapJson["pandoras"]["valueMultiplierGold"].Integer();
	config.pandoraMultiplierExperience = randomMapJson["pandoras"]["valueMultiplierExperience"].Integer();
	config.pandoraMultiplierSpells = randomMapJson["pandoras"]["valueMultiplierSpells"].Integer();
	config.pandoraSpellSchool = randomMapJson["pandoras"]["valueSpellSchool"].Integer();
	config.pandoraSpell60 = randomMapJson["pandoras"]["valueSpell60"].Integer();
	config.singleThread = randomMapJson["singleThread"].Bool();
	const auto & zonePlacementJson = randomMapJson["zonePlacement"];
	config.zonePlacement.attempts = zonePlacementJson["attempts"].Integer();
	config.zonePlacement.scoreDirect = zonePlacementJson["scoreDirect"].Integer();
	config.zonePlacement.scoreGate = zonePlacementJson["scoreSubterraneanGate"].Integer();
	config.zonePlacement.scoreMonolith = zonePlacementJson["scoreMonolith"].Integer();
	config.zonePlacement.maxGateDistance = zonePlacementJson["maxGateDistance"].Integer();
	config.zonePlacement.playerRepulsion = zonePlacementJson["playerRepulsion"].Float();
}

const CMapGenerator::Config & CMapGenerator::getConfig() const
{
	return config;
}

//must be instantiated in .cpp file for access to complete types of all member fields
CMapGenerator::~CMapGenerator() = default;

const CMapGenOptions& CMapGenerator::getMapGenOptions() const
{
	return mapGenOptions;
}

void CMapGenerator::initQuestArtsRemaining()
{
	//TODO: Move to QuestArtifactPlacer?
	const auto excludedArtifacts = artifactRandomPool::exclusionsFromSetting(
		map->mapInstance->getSettings().getValue(EGameSettings::ARTIFACTS_RANDOM_POOL_EXCLUSIONS));
	for (auto artID : LIBRARY->arth->getDefaultAllowed())
	{
		auto art = artID.toArtifact();
		//Don't use parts of combined artifacts
		if (!excludedArtifacts.contains(artID) && art->aClass == EArtifactClass::ART_TREASURE && LIBRARY->arth->legalArtifact(art->getId()) && art->getPartOf().empty())
			questArtifacts.push_back(art->getId());
	}
}

std::unique_ptr<CMap> CMapGenerator::generate()
{
	const auto * mapTemplate = mapGenOptions.getMapTemplate();
	const int limit = mapTemplate && mapTemplate->hasSealedLands() ? SEALED_LANDS_ATTEMPTS : 1;
	for(attempts = 1; ; ++attempts)
	{
		try
		{
			return generateOnce();
		}
		catch(const rmgException & e)
		{
			if(attempts == limit)
			{
				logGlobal->error("Random map generation received exception: %s", e.what());
				if(limit == 1)
					throw;
				throw rmgException(LIBRARY->generaltexth->translate("vcmi.tournament.sealedLands.failed"));
			}
			logGlobal->info("Random map %d of %d is refused: %s", attempts, limit, e.what());
		}
		startOver();
	}
}

void CMapGenerator::startOver()
{
	rand = std::make_unique<CRandomGenerator>(static_cast<int>(static_cast<uint32_t>(randomSeed) + attempts));
	monolithIndex = 0;
	reservedGates.clear();
	questArtifacts.clear();
	placer.reset();
	map = std::make_unique<RmgMap>(mapGenOptions, callback);
	placer = std::make_shared<CZonePlacer>(*map, config.zonePlacement);
}

void CMapGenerator::sealLands()
{
	const rmg::SealedLands lands(*map, *mapGenOptions.getMapTemplate(), randomSeed);
	auto & finished = map->getMap(this);
	finished.setProtectedAdventureMobilityTiles(lands.borderTiles());
	if(const auto fault = lands.findFault(finished))
		throw rmgException("The two sides cannot be kept apart fairly on this map (" + fault->details + ")");

	CMapEvent notice;
	notice.name = "sealedLands";
	notice.message = MetaString::createFromTextID("vcmi.tournament.sealedLands.start");
	notice.players.insert(PlayerColor::ALL_PLAYERS().begin(), PlayerColor::ALL_PLAYERS().end());
	notice.humanAffected = true;
	notice.computerAffected = false;
	finished.events.push_back(notice);
}

std::unique_ptr<CMap> CMapGenerator::generateOnce()
{
	Load::Progress::reset();
	Load::Progress::setupStepsTill(5, 30);
	addHeaderInfo();
	map->initTiles(*this, *rand);
	Load::Progress::step();
	initQuestArtsRemaining();
	genZones();
	Load::Progress::step();
	map->getMap(this).calculateGuardingGreaturePositions(); //clear map so that all tiles are unguarded
	map->addModificators();
	Load::Progress::step(3);
	fillZones();
	if(mapGenOptions.getMapTemplate()->hasSealedLands())
		sealLands();
	newHorizonsGovernors::applyGovernorsRequest(*map->mapInstance, governorsRequest);
	CRandomGenerator specializationRandom(randomSeed);
	newHorizonsTowns::assignRandomSpecializations(*map->mapInstance, specializationRandom);
	//updated guarded tiles will be calculated in CGameState::initMapObjects()
	map->getZones().clear();

	// undo manager keeps pointers to object that might be removed during gameplay. Remove them to prevent any hanging pointer after gameplay
	map->getEditManager()->getUndoManager().clearAll();
	Load::Progress::finish();

	map->mapInstance->creationDateTime = std::time(nullptr);
	map->mapInstance->author = MetaString::createFromTextID("core.genrltxt.740");
	const auto * mapTemplate = mapGenOptions.getMapTemplate();
	if(mapTemplate)
		map->mapInstance->mapVersion = MetaString::createFromRawString(mapTemplate->getName());

	return std::move(map->mapInstance);
}

MetaString CMapGenerator::getMapDescription() const
{
	const TextIdentifier mainPattern("vcmi", "randomMap", "description");
	const TextIdentifier isHuman("vcmi", "randomMap", "description", "isHuman");
	const TextIdentifier townChoiceIs("vcmi", "randomMap", "description", "townChoice");
	const std::array waterContent = {
		TextIdentifier("vcmi", "randomMap", "description", "water", "none"),
		TextIdentifier("vcmi", "randomMap", "description", "water", "normal"),
		TextIdentifier("vcmi", "randomMap", "description", "water", "islands")
	};
	const std::array monsterStrength = {
		TextIdentifier("vcmi", "randomMap", "description", "monster", "weak"),
		TextIdentifier("vcmi", "randomMap", "description", "monster", "normal"),
		TextIdentifier("vcmi", "randomMap", "description", "monster", "strong")
	};

	const auto * mapTemplate = mapGenOptions.getMapTemplate();
	int monsterStrengthIndex = mapGenOptions.getMonsterStrength() - EMonsterStrength::GLOBAL_WEAK; //does not start from 0

	MetaString result = MetaString::createFromTextID(mainPattern.get());

	result.replaceRawString(mapTemplate->getName());
	result.replaceNumber(map->width());
	result.replaceNumber(map->height());
	result.replaceNumber(map->levels());
	result.replaceNumber(mapGenOptions.getHumanOrCpuPlayerCount());
	result.replaceNumber(mapGenOptions.getCompOnlyPlayerCount());
	result.replaceTextID(waterContent.at(mapGenOptions.getWaterContent()).get());
	result.replaceTextID(monsterStrength.at(monsterStrengthIndex).get());

	for(const auto & pair : mapGenOptions.getPlayersSettings())
	{
		const auto & pSettings = pair.second;

		if(pSettings.getPlayerType() == EPlayerType::HUMAN)
		{
			result.appendTextID(isHuman.get());
			result.replaceName(pSettings.getColor());
		}

		if(pSettings.getStartingTown() != FactionID::RANDOM)
		{
			result.appendTextID(townChoiceIs.get());
			result.replaceName(pSettings.getColor());
			result.replaceName(pSettings.getStartingTown());
		}
	}

	return result;
}

void CMapGenerator::addPlayerInfo()
{
	// Teams are already configured in CMapGenOptions. However, it's not the case when it comes to map editor

	std::set<TeamID> teamsTotal;

	if (mapGenOptions.arePlayersCustomized())
	{
		// Simply copy existing settings set in GUI

		for (const auto & player : mapGenOptions.getPlayersSettings())
		{
			PlayerInfo playerInfo;
			playerInfo.team = player.second.getTeam();
			if (player.second.getPlayerType() == EPlayerType::COMP_ONLY)
			{
				playerInfo.canHumanPlay = false;
			}
			else
			{
				playerInfo.canHumanPlay = true;
			}
			map->getMap(this).players[player.first.getNum()] = playerInfo;
			teamsTotal.insert(player.second.getTeam());
		}
	}
	else
	{
		// Assign standard teams (in map editor)

		// Calculate which team numbers exist

		enum ETeams {CPHUMAN = 0, CPUONLY = 1, AFTER_LAST = 2}; // Used as a kind of a local named array index, so left as enum, not enum class
		std::array<std::list<int>, 2> teamNumbers;
		
		int teamOffset = 0;
		int playerCount = 0;
		int teamCount = 0;

		// FIXME: Player can be any color, not just 0
		for (int i = CPHUMAN; i < AFTER_LAST; ++i)
		{
			if (i == CPHUMAN)
			{
				playerCount = mapGenOptions.getHumanOrCpuPlayerCount();
				teamCount = mapGenOptions.getTeamCount();
			}
			else
			{
				playerCount = mapGenOptions.getCompOnlyPlayerCount();
				teamCount = mapGenOptions.getCompOnlyTeamCount();
			}

			if(playerCount == 0)
			{
				continue;
			}
			int playersPerTeam = playerCount / (teamCount == 0 ? playerCount : teamCount);
			int teamCountNorm = teamCount;
			if(teamCountNorm == 0)
			{
				teamCountNorm = playerCount;
			}
			for(int j = 0; j < teamCountNorm; ++j)
			{
				for(int k = 0; k < playersPerTeam; ++k)
				{
					teamNumbers[i].push_back(j + teamOffset);
				}
			}
			for(int j = 0; j < playerCount - teamCountNorm * playersPerTeam; ++j)
			{
				teamNumbers[i].push_back(j + teamOffset);
			}
			teamOffset += teamCountNorm;
		}
		logGlobal->info("Current player settings size: %d",  mapGenOptions.getPlayersSettings().size());

		// Team numbers are assigned randomly to every player
		//TODO: allow to customize teams in rmg template
		for(const auto & pair : mapGenOptions.getPlayersSettings())
		{
			const auto & pSettings = pair.second;
			PlayerInfo player;
			player.canComputerPlay = true;
			int j = (pSettings.getPlayerType() == EPlayerType::COMP_ONLY) ? CPUONLY : CPHUMAN;
			if (j == CPHUMAN)
			{
				player.canHumanPlay = true;
			}

			if(pSettings.getTeam() != TeamID::NO_TEAM)
			{
				player.team = pSettings.getTeam();
			}
			else
			{
				if (teamNumbers[j].empty())
				{
					logGlobal->error("Not enough places in team for %s player", ((j == CPUONLY) ? "CPU" : "CPU or human"));
					assert (teamNumbers[j].size());
				}
				auto itTeam = RandomGeneratorUtil::nextItem(teamNumbers[j], *rand);
				player.team = TeamID(*itTeam);
				teamNumbers[j].erase(itTeam);
			}
			teamsTotal.insert(player.team);
			map->getMap(this).players[pSettings.getColor().getNum()] = player;
		}

		logGlobal->info("Current team count: %d", teamsTotal.size());

	}
	// FIXME: 0
	// Can't find info for player 0 (starting zone)
	// Can't find info for player 1 (starting zone)

	map->getMap(this).howManyTeams = teamsTotal.size();
}

void CMapGenerator::genZones()
{
	placer->placeZones(rand.get());
	placer->assignZones(rand.get());
	placer->RemoveRoadsForWideConnections();
	
	CRoadRandomizer roadRandomizer(*map);
	roadRandomizer.dropRandomRoads(rand.get());

	logGlobal->info("Zones generated successfully");
}

void CMapGenerator::addWaterTreasuresInfo()
{
	if (!getZoneWater())
		return;

	//add treasures on water
	for (const auto& treasureInfo : getConfig().waterTreasure)
	{
		getZoneWater()->addTreasureInfo(treasureInfo);
	}
}

void CMapGenerator::fillZones()
{
	addWaterTreasuresInfo();

	logGlobal->info("Started filling zones");

	size_t numZones = map->getZones().size();

	//we need info about all town types to evaluate dwellings and pandoras with creatures properly
	//place main town in the middle

	Load::Progress::setupStepsTill(numZones, 50);
	for (const auto& it : map->getZones())
	{
		it.second->initFreeTiles();
		it.second->initModificators();
		Progress::Progress::step();
	}

	std::vector<std::shared_ptr<Zone>> treasureZones;

	TModificators allJobs;
	for (auto& it : map->getZones())
	{
		allJobs.splice(allJobs.end(), it.second->getModificators());
	}

	Load::Progress::setupStepsTill(allJobs.size(), 240);

	const bool singleWorker = tbb::global_control::active_value(tbb::global_control::max_allowed_parallelism) <= 1
		|| tbb::this_task_arena::max_concurrency() <= 1;
	if (config.singleThread || singleWorker) //No worker can progress queued jobs while this thread polls readiness.
	{
		while (!allJobs.empty())
		{
			for (auto it = allJobs.begin(); it != allJobs.end();)
			{
				if ((*it)->isReady())
				{
					auto jobCopy = *it;
					jobCopy->run();
					Progress::Progress::step(); //Update progress bar
					allJobs.erase(it);
					break; //Restart from the first job
				}
				else
				{
					++it;
				}
			}
		}
	}
	else
	{
		tbb::task_group pool;

		while (!allJobs.empty())
		{
			for (auto it = allJobs.begin(); it != allJobs.end();)
			{
				if ((*it)->isFinished())
				{
					it = allJobs.erase(it);
					Progress::Progress::step();
				}
				else if ((*it)->isReady())
				{
					auto jobCopy = *it;
					pool.run([this, jobCopy]() -> void
						{
							jobCopy->run();
							Progress::Progress::step(); //Update progress bar
						}
					);
					it = allJobs.erase(it);
				}
				else
				{
					++it;
				}
			}
		}

		//Wait for all the tasks
		pool.wait();
	}

	for (const auto& it : map->getZones())
	{
		if (it.second->getType() == ETemplateZoneType::TREASURE)
			treasureZones.push_back(it.second);
	}

	//find place for Grail
	if (treasureZones.empty())
	{
		for (const auto& it : map->getZones())
			if (it.second->getType() != ETemplateZoneType::WATER)
				treasureZones.push_back(it.second);
	}
	auto grailZone = *RandomGeneratorUtil::nextItem(treasureZones, *rand);

	map->getMap(this).grailPos = *RandomGeneratorUtil::nextItem(grailZone->freePaths()->getTiles(), *rand);
	map->getMap(this).reindexObjects();

	logGlobal->info("Zones filled successfully");

	Load::Progress::set(250);
}

void CMapGenerator::addHeaderInfo()
{
	auto& m = map->getMap(this);
	m.version = EMapFormat::VCMI;
	m.width = mapGenOptions.getWidth();
	m.height = mapGenOptions.getHeight();
	m.mapLayers = mapGenOptions.getLevelMapLayers();
	m.name = mapGenOptions.getMapName();
	m.description = getMapDescription();
	m.difficulty = EMapDifficulty::NORMAL;
	addPlayerInfo();
	m.waterMap = (mapGenOptions.getWaterContent() != EWaterContent::EWaterContent::NONE);
	m.banWaterContent();
	m.overrideGameSettings(mapGenOptions.getMapTemplate()->getMapSettings());

	for (const auto & spell : mapGenOptions.getMapTemplate()->getBannedSpells())
		m.allowedSpells.erase(spell);

	for (const auto & artifact : mapGenOptions.getMapTemplate()->getBannedArtifacts())
		m.allowedArtifact.erase(artifact);

	for (const auto & skill : mapGenOptions.getMapTemplate()->getBannedSkills())
		m.allowedAbilities.erase(skill);

	for (const auto & hero : mapGenOptions.getMapTemplate()->getBannedHeroes())
		m.allowedHeroes.erase(hero);

	for (const auto & spell : mapGenOptions.getMapTemplate()->getEnabledSpells())
		m.allowedSpells.insert(spell);

	for (const auto & artifact : mapGenOptions.getMapTemplate()->getEnabledArtifacts())
		m.allowedArtifact.insert(artifact);

	for (const auto & skill : mapGenOptions.getMapTemplate()->getEnabledSkills())
		m.allowedAbilities.insert(skill);

	for (const auto & hero : mapGenOptions.getMapTemplate()->getEnabledHeroes())
		m.allowedHeroes.insert(hero);
}

int CMapGenerator::getNextMonlithIndex()
{
	std::lock_guard lock(monolithIndexMutex);

	while (true)
	{
		if (monolithIndex >= LIBRARY->objtypeh->knownSubObjects(Obj::MONOLITH_TWO_WAY).size())
			throw rmgException(boost::str(boost::format("There is no Monolith Two Way with index %d available!") % monolithIndex));
		else
		{
			//Skip modded Monoliths which can't beplaced on every terrain
			auto templates = LIBRARY->objtypeh->getHandlerFor(Obj::MONOLITH_TWO_WAY, monolithIndex)->getTemplates();
			if (templates.empty() || !templates[0]->canBePlacedAtAnyTerrain())
			{
				monolithIndex++;
			}
			else
			{
				return monolithIndex++;
			}
		}
	}
}

bool CMapGenerator::canReserveGatePairLocked(const int3 & posA, const int3 & posB) const
{
	// Squared 2D distance between the two ends of this pair (z is ignored - gates pair across levels).
	const int pairSqr = static_cast<int>(posA.dist2dSQ(posB));

	// Admissible only if both new gates stay strictly farther from every reserved opposite-level gate than
	// from their own partner, and than that gate is from its partner - that keeps every gate's nearest
	// opposite-level gate equal to its intended one. Ties are rejected, postInit breaks them by order.
	auto conflicts = [&](const int3 & pos)
	{
		for(const auto & g : reservedGates)
		{
			if(g.pos.z == pos.z)
				continue; // same level never pairs
			const int d = static_cast<int>(g.pos.dist2dSQ(pos));
			if(d <= pairSqr || d <= g.pairingDistanceSqr)
				return true;
		}
		return false;
	};

	return !conflicts(posA) && !conflicts(posB);
}

bool CMapGenerator::canReserveGatePair(const int3 & posA, const int3 & posB) const
{
	std::lock_guard lock(gateReservationMutex);
	return canReserveGatePairLocked(posA, posB);
}

bool CMapGenerator::reserveGatePair(const int3 & posA, const int3 & posB)
{
	std::lock_guard lock(gateReservationMutex);

	if(!canReserveGatePairLocked(posA, posB))
		return false;

	const int pairSqr = static_cast<int>(posA.dist2dSQ(posB));
	reservedGates.push_back({posA, pairSqr});
	reservedGates.push_back({posB, pairSqr});
	return true;
}

std::shared_ptr<CZonePlacer> CMapGenerator::getZonePlacer() const
{
	return placer;
}

const std::vector<ArtifactID> & CMapGenerator::getAllPossibleQuestArtifacts() const
{
	return questArtifacts;
}

const std::vector<HeroTypeID> CMapGenerator::getAllPossibleHeroes() const
{
	auto isWaterMap = map->getMap(this).isWaterMap();
	//Skip heroes that were banned, including the ones placed in prisons
	std::vector<HeroTypeID> ret;

	for (HeroTypeID hero : map->getMap(this).allowedHeroes)
	{
		auto * h = dynamic_cast<const CHero*>(LIBRARY->heroTypes()->getById(hero));
		if(h->onlyOnWaterMap && !isWaterMap)
			continue;

		if(h->onlyOnMapWithoutWater && isWaterMap)
			continue;

		bool heroUsedAsStarting = false;
		for (auto const & player : map->getMapGenOptions().getPlayersSettings())
		{
			if (player.second.getStartingHero() == hero)
			{
				heroUsedAsStarting = true;
				break;
			}
		}

		if (heroUsedAsStarting)
			continue;

		ret.push_back(hero);
	}
	return ret;
}

void CMapGenerator::banQuestArt(const ArtifactID & id)
{
	map->getMap(this).allowedArtifact.erase(id);
}

void CMapGenerator::unbanQuestArt(const ArtifactID & id)
{
	map->getMap(this).allowedArtifact.insert(id);
}

Zone * CMapGenerator::getZoneWater() const
{
	for(auto & z : map->getZones())
		if(z.second->getType() == ETemplateZoneType::WATER)
			return z.second.get();
	return nullptr;
}
