/*
 * IGameInfoCallback.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include <memory>

#include "../constants/EntityIdentifiers.h"
#include "../constants/Enumerations.h"
#include "../int3.h"
#include "../LeadershipMode.h"
#include "Calendar.h"
#include "../entities/creature/NewHorizonsCreatureCategoryRules.h"

#include <vcmi/scripting/ApiTags.h>

struct StartInfo;

class CGHeroInstance;
class CGObjectInstance;

struct PlayerSettings;
struct TerrainTile;
struct InfoAboutHero;
struct InfoAboutTown;
struct TeamState;
struct TurnTimerInfo;
struct ArtifactLocation;

class IGameSettings;
class JsonNode;
class PlayerState;
class UpgradeInfo;
class CMapHeader;
namespace nativeRules { class CapturedRulePool; class CompiledCapabilityRules; class CapturedRuleDocument; }
class CGameState;
namespace tournament { class Match; }
class PathfinderConfig;
class CArtifactSet;
class CArmedInstance;
class CGTeleport;
class CGTownInstance;
class IMarket;

using FowTilesType = std::set<int3>;

namespace newHorizonsGovernors { enum class ProjectType : int8_t; struct ProjectState; }

namespace scripting
{
class Pool;
}

namespace vstd
{
class RNG;
}

/// Provide interfaces through which map objects can access game state data
/// TODO: currently it is also used as Environment::GameCb. Consider separating these two interfaces
class DLL_LINKAGE IGameInfoCallback : boost::noncopyable, public scripting::ApiRawPointer<IGameInfoCallback>
{
public:
	~IGameInfoCallback() = default;

	/// Access underlying non-const gamestate
	/// TODO: remove ASAP
	virtual CGameState & gameState() = 0;

	/// Access underlying gamestate
	/// TODO: remove
	virtual const CGameState & gameState() const = 0;

	/// Returns Calendar wrapper for current in-game date.
	virtual Calendar getCalendar() const = 0;
	virtual newHorizonsGovernors::ProjectState getGovernorProject(ObjectInstanceID town) const;
	virtual int getGovernorDevelopmentLevel(ObjectInstanceID target) const { return 0; }
	virtual int getGovernorProjectRank(newHorizonsGovernors::ProjectType type, ObjectInstanceID target) const { return 0; }
	virtual int getGovernorLastServiceDay(ObjectInstanceID town) const { return 0; }

	/// Returns Calendar wrapper for arbitrary day count, interpreted using current game settings.
	Calendar getCalendar(int day) const { return Calendar(getSettings(), day); }

	/// Return pointer to static map header for current map
	virtual const CMapHeader * getMapHeader() const = 0;

	/// Returns post-randomized startin information on current game
	virtual const StartInfo * getStartInfo() const = 0;

	/// Returns true if corresponding spell is allowed, and not banned in map settings
	virtual bool isAllowed(SpellID id) const = 0;
	/// Returns true if corresponding artifact is allowed, and not banned in map settings
	virtual bool isAllowed(ArtifactID id) const = 0;
	/// Returns true if corresponding secondary skill is allowed, and not banned in map settings
	virtual bool isAllowed(SecondarySkill id) const = 0;

	/// Returns true if specified tile is visible for specific player. Player must be valid
	virtual bool isVisibleFor(int3 pos, PlayerColor player) const = 0;

	/// Returns true if specified object is visible for specific player. Player must be valid
	virtual bool isVisibleFor(const CGObjectInstance * obj, PlayerColor player) const = 0;

	//// Returns game settings for current map
	virtual const IGameSettings & getSettings() const = 0;
	/// Administrative information is restricted to owned towns and visible tiles.
	virtual ObjectInstanceID getGovernorJurisdictionTown(const int3 & tile) const { return ObjectInstanceID::NONE; }
	virtual ObjectInstanceID getGovernorJurisdictionObject(ObjectInstanceID object) const { return ObjectInstanceID::NONE; }
	virtual std::vector<int3> getGovernorJurisdictionTiles(ObjectInstanceID town) const { return {}; }
	virtual int getGovernorJurisdictionExpansion(ObjectInstanceID town) const { return -1; }
	virtual bool canGovernorJurisdictionClaimNext(ObjectInstanceID town, ObjectInstanceID object) const { return false; }
	/// Artifacts excluded from generated random pools in this saved world. Empty for legacy contexts.
	virtual const std::set<ArtifactID> & getRandomArtifactPoolExclusions() const;
	/// Saved ruleset snapshot, not the currently loaded mod defaults. Empty means legacy.
	virtual const JsonNode & getHeroCommandRules() const;
	virtual const JsonNode & getMagicRules() const;
	virtual std::shared_ptr<const nativeRules::CapturedRuleDocument> getCapturedMagicRules() const { return {}; }
	virtual const JsonNode & getHeroDevelopmentRules() const;
	virtual const JsonNode & getHeroCapabilityRules() const;
	virtual bool isLeadershipBypassed() const { return false; }
	/// Captured match-wide Leadership rule; contexts without a world use the historical Soft rule.
	virtual LeadershipMode getLeadershipMode() const { return leadershipModes::DEFAULT; }
	/// Captured match-wide Governors rule (the map's towns.governors setting). When off,
	/// towns use Core Stewardship and vanilla Hall values; no governor system exists.
	bool areGovernorsEnabled() const;
	/// Captured match-wide Day's March rule; contexts without a world keep it on.
	virtual bool isDaysMarchEnabled() const { return true; }
	/// Captured match-wide Caravans rule. Off: no dispatch, Caravan UI or caravan-support
	/// projects for anyone. Contexts without a world keep it on.
	virtual bool areCaravansEnabled() const { return true; }
	/// Captured match-wide Fog of War rule; contexts without a world keep it off.
	virtual bool isFogOfWarEnabled() const { return false; }
	/// Schedule and score of Tournament mode; nullptr in an ordinary match and in contexts without a world.
	virtual const tournament::Match * getTournament() const { return nullptr; }
	virtual const JsonNode & getHeroMasteryRules() const;
	virtual const JsonNode & getHeroPerkRules() const;
	/// Authoritative initialization/import admission only. Queries use immutable
	/// captured components; no frontend command or gameplay mutation is exposed.
	virtual nativeRules::CapturedRulePool * getCapturedRulePoolForAdmission() const;
	virtual const nativeRules::CompiledCapabilityRules * getCompiledHeroCapabilityRules() const;
	virtual const newHorizonsCreatures::CreatureCategoryRules & getCreatureCategoryRules() const;
	/// Weekly base growth from the saved New Horizons creature rules, or the
	/// installed creature definition for legacy/unmapped worlds.
	int getCreatureBaseGrowth(CreatureID creature) const;
	/// Optional saved override for the legacy horde addition; absent preserves
	/// the creature definition's value.
	std::optional<int> getCreatureHordeGrowthOverride(CreatureID creature) const;
	/// Actual saved world only; absent/unmapped creatures have no category.
	virtual std::optional<newHorizonsCreatures::CreatureCategoryView> getCreatureCategory(CreatureID creature) const;
	std::vector<SpellSchool> getActiveSpellSchools() const;
	std::vector<SpellSchool> getSpellSchools(SpellID spell) const;
	int getSpellLevel(SpellID spell) const;

	/// Returns dimesions for current map. 'z' coordinate indicates number of level (2 for maps with underground layer)
	virtual int3 getMapSize() const = 0;
	/// Returns true if tile with specified position exists within map
	virtual bool isInTheMap(const int3 &pos) const = 0;

	/// Returns pointer to specified team. Team must be valid
	virtual const TeamState * getTeam(TeamID teamID) const = 0;
	/// Returns pointer to specified team. Player must be valid. Players without belong to a team with single member
	virtual const TeamState * getPlayerTeam(PlayerColor color) const = 0;
	/// Returns current state of a specific player. Player must be valid
	virtual const PlayerState * getPlayerState(PlayerColor color, bool verbose = true) const = 0;
	/// Gold price for the next successful Tavern hire by this player.
	int getHeroRecruitmentGoldCost(PlayerColor player) const;
	/// Gold price for the next successful Tavern hire by this player at a specific town (if any).
	int getHeroRecruitmentGoldCost(PlayerColor player, const CGTownInstance * town) const;
	/// Returns starting settings of a specified player. Player must be valid
	virtual const PlayerSettings * getPlayerSettings(PlayerColor color) const = 0;
	/// Returns relations (allies, enemies, etc) of two specified, valid players
	virtual PlayerRelations getPlayerRelations(PlayerColor color1, PlayerColor color2) const = 0;
	/// Returns number of wandering heroes or wandering and garrisoned heroes for specified player
	virtual int getHeroCount(PlayerColor player, bool includeGarrisoned) const = 0;
	/// Returns in-game status if specified player. Player must be valid
	virtual EPlayerStatus getPlayerStatus(PlayerColor player, bool verbose = true) const = 0;
	/// Returns amount of resource of a specific type owned by a specified player
	virtual int getResource(PlayerColor Player, GameResID which) const = 0;

	/// Returns pointer to hero using provided object ID. Returns null on failure
	virtual const CGHeroInstance * getHero(ObjectInstanceID objid) const = 0;
	/// Returns pointer to town using provided object ID. Returns null on failure
	virtual const CGTownInstance * getTown(ObjectInstanceID objid) const = 0;
	/// Returns pointer to object using provided object ID. Returns null on failure
	virtual const CGObjectInstance * getObj(ObjectInstanceID objid, bool verbose = true) const = 0;
	/// Returns pointer to object using provided object ID. Returns null on failure
	virtual const CGObjectInstance * getObjInstance(ObjectInstanceID oid) const = 0;
	/// Returns pointer to artifact using provided object ID. Returns null on failure
	virtual const CArtifactInstance * getArtInstance(ArtifactInstanceID aid) const = 0;

	/// Returns pointer to specified tile or nullptr on error
	virtual const TerrainTile * getTile(int3 tile, bool verbose = true) const = 0;
	/// Returns pointer to specified tile without checking for permissions. Avoid its usage!
	virtual const TerrainTile * getTileUnchecked(int3 tile) const = 0;
	/// Returns pointer to top-most object on specified tile, or nullptr on error
	virtual const CGObjectInstance * getTopObj(int3 pos) const = 0;
	/// Returns whether it is possible to dig for Grail on specified tile
	virtual EDiggingStatus getTileDigStatus(int3 tile, bool verbose = true) const = 0;
	/// Returns the places of all dug holes on the map
	virtual std::vector<int3> getHoles() const;
	/// Calculates pathfinding data into specified pathfinder config
	virtual void calculatePaths(const std::shared_ptr<PathfinderConfig> & config) const = 0;

	/// Returns position of creature that guards specified tile, or invalid tile if there are no guards
	virtual int3 guardingCreaturePosition (int3 pos) const = 0;
	/// Return true if src tile is visitable from dst tile
	virtual bool checkForVisitableDir(const int3 & src, const int3 & dst) const = 0;
	/// Returns all wandering monsters that guard specified tile
	virtual std::vector<const CGObjectInstance *> getGuardingCreatures (int3 pos) const = 0;
	/// Returns the guardians that still block passage for this hero.
	/// The default implementation filters the regular list via hero-aware object passability.
	virtual std::vector<const CGObjectInstance *> getGuardingCreatures(int3 pos, const CGHeroInstance * hero) const;
	/// Returns if tile is guarded by wandering monsters without checking whether player has access to the tile. AVOID USAGE.
	virtual bool isTileGuardedUnchecked(int3 tile) const = 0;

	/// Returns all tiles within specified range with specific tile visibility mode
	virtual void getTilesInRange(FowTilesType & tiles, const int3 & pos, int radius, ETileVisibility mode, std::optional<PlayerColor> player = std::optional<PlayerColor>(), int3::EDistanceFormula formula = int3::DIST_2D) const = 0;

	/// returns all tiles on given level (-1 - both levels, otherwise number of level)
	virtual void getAllTiles(FowTilesType &tiles, std::optional<PlayerColor> player, int level, const std::function<bool(const TerrainTile *)> & filter) const = 0;

	virtual std::vector<ObjectInstanceID> getVisibleTeleportObjects(std::vector<ObjectInstanceID> ids, PlayerColor player)  const  = 0;
	virtual std::vector<ObjectInstanceID> getTeleportChannelEntrances(TeleportChannelID id, PlayerColor Player = PlayerColor::UNFLAGGABLE) const  = 0;
	virtual std::vector<ObjectInstanceID> getTeleportChannelExits(TeleportChannelID id, PlayerColor Player = PlayerColor::UNFLAGGABLE) const  = 0;
	virtual bool isTeleportChannelImpassable(TeleportChannelID id, PlayerColor player = PlayerColor::UNFLAGGABLE) const  = 0;
	virtual bool isTeleportChannelBidirectional(TeleportChannelID id, PlayerColor player = PlayerColor::UNFLAGGABLE) const  = 0;
	virtual bool isTeleportChannelUnidirectional(TeleportChannelID id, PlayerColor player = PlayerColor::UNFLAGGABLE) const  = 0;
	virtual bool isTeleportEntrancePassable(const CGTeleport * obj, PlayerColor player) const  = 0;

	virtual const scripting::Pool & getScriptContextPool() const = 0;

};
