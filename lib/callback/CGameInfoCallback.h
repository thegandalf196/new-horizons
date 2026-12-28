/*
 * CGameInfoCallback.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "MapInfoCallback.h"
#include "../spells/SpellCostBreakdown.h"

struct HeroSighting;
struct SThievesGuildInfo;
class ITranslator;
class CPathfinder;
class RememberedMap;
class TeamSight;
class Player;

class DLL_LINKAGE CGameInfoCallback : public MapInfoCallback
{
protected:
	const CMap * getMapConstPtr() const override;
	bool hasAccess(std::optional<PlayerColor> playerId) const;
	bool canGetFullInfo(const CGObjectInstance *obj) const; //true we player owns obj or ally owns obj or privileged mode
	/// The map as the player's team knows it. None: whoever asks is answered from the live map.
	const RememberedMap * knownMap() const;

public:
	using IGameInfoCallback::getGuardingCreatures;

	const JsonNode & getMagicRules() const override;
	std::shared_ptr<const nativeRules::CapturedRuleDocument> getCapturedMagicRules() const override;
	const JsonNode & getHeroDevelopmentRules() const override;
	const JsonNode & getHeroCapabilityRules() const override;
	bool isLeadershipBypassed() const override;
	LeadershipMode getLeadershipMode() const override;
	bool isDaysMarchEnabled() const override;
	bool areCaravansEnabled() const override;
	bool isFogOfWarEnabled() const override;
	const tournament::Match * getTournament() const override;
	const JsonNode & getHeroMasteryRules() const override;
	const JsonNode & getHeroPerkRules() const override;
	const nativeRules::CompiledCapabilityRules * getCompiledHeroCapabilityRules() const override;
	const newHorizonsCreatures::CreatureCategoryRules & getCreatureCategoryRules() const override;
	const std::set<ArtifactID> & getRandomArtifactPoolExclusions() const override;
	//various

	Calendar getCalendar() const override;
	using MapInfoCallback::getCalendar;
	const StartInfo * getStartInfo() const override;
	const StartInfo * getInitialStartInfo() const;
	const scripting::Pool & getScriptContextPool() const override;

	//player

	virtual std::optional<PlayerColor> getPlayerID() const;
	const Player * getPlayer(PlayerColor color) const;
	const PlayerState * getPlayerState(PlayerColor color, bool verbose = true) const override;
	int getResource(PlayerColor Player, GameResID which) const override;
	PlayerRelations getPlayerRelations(PlayerColor color1, PlayerColor color2) const override;
	void getThievesGuildInfo(SThievesGuildInfo & thi, const CGObjectInstance * obj);
	EPlayerStatus getPlayerStatus(PlayerColor player, bool verbose = true) const override;
	bool isPlayerMakingTurn(PlayerColor player) const;
	const PlayerSettings * getPlayerSettings(PlayerColor color) const override;
	TurnTimerInfo getPlayerTurnTime(PlayerColor color) const;

	//map

	bool isVisibleFor(int3 pos, PlayerColor player) const override;
	bool isVisibleFor(const CGObjectInstance * obj, PlayerColor player) const override;
	bool isVisible(const CGObjectInstance * obj) const;
	/// Whether the barriers of the map keep these places apart for good, seen or not. The players are told at the
	/// start of a match without contact between the sides.
	bool areSealedApart(const int3 & from, const int3 & to) const;
	/// Whether a flight or Dimension Door between the tiles would cross a protected barrier of the map.
	bool crossesProtectedBarrier(const int3 & from, const int3 & to) const;
	bool isVisible(int3 pos) const;
	/// The picture tells explored land from the land seen at this moment. Otherwise isSeenNow() repeats isVisible().
	bool distinguishesRememberedLand() const;
	/// The player's team explored the tile and watches it now.
	bool isSeenNow(int3 pos) const;
	/// It watches any part of the object. Always true for the player's own.
	bool isSeenNow(const CGObjectInstance * obj) const;
	/// The same answers for many tiles. Asked only with distinguishesRememberedLand(); take a new one after every pack.
	TeamSight getTeamSight() const;
	/// Changes with every change of what any team sees now, so that a picture of it can be kept.
	uint64_t getSightRevision() const;
	/// Another number after every change of what the player remembers of objects out of sight; the same while
	/// nothing is remembered. Routes found under another number are out of date.
	uint64_t getMemoryRevision() const;
	/// The player is told what the team remembers, which may differ from what is.
	bool answersFromMemory() const;
	/// Where the team last saw the rival heroes that it does not see now. Empty unless answersFromMemory().
	const std::map<ObjectInstanceID, HeroSighting> & getHeroSightings() const;
	/// Another number after every change of any team's sightings.
	uint64_t getSightingsRevision() const;
	/// Every object on the map, or those the player knows of as the team last saw them.
	std::vector<const CGObjectInstance *> getKnownObjects() const;

	//armed object

	void fillUpgradeInfo(const CArmedInstance *obj, SlotID stackPos, UpgradeInfo &out) const;

	//hero

	int getHeroCount(PlayerColor player, bool includeGarrisoned) const override;
	std::vector<const CGHeroInstance*> getHeroes(PlayerColor player) const;
	bool getHeroInfo(const CGObjectInstance * hero, InfoAboutHero & dest, const CGObjectInstance * selectedObject = nullptr) const;
	int32_t getSpellCost(const spells::Spell * sp, const CGHeroInstance * caster) const;
	/// Read-only cost detail in the saved rules and visible battle context.
	SpellCostBreakdown getSpellCostBreakdown(const spells::Spell * sp, const CGHeroInstance * caster) const;
	int64_t estimateSpellDamage(const CSpell * sp, const CGHeroInstance * hero) const;
	const CArtifactSet * getArtSet(const ArtifactLocation & loc) const;

	//objects

	const CGObjectInstance * getObj(ObjectInstanceID objId, bool verbose = true) const override; // Get with some checks and visibility checks. Raw get is MapInfoCallback::getObjInstance
	/// Without the checks of getObj, but a player is still told only of what the team knows.
	const CGObjectInstance * getObjInstance(ObjectInstanceID oid) const override;
	std::vector<const CGObjectInstance *> getBlockingObjs(int3 pos) const;
	std::vector<const CGObjectInstance *> getVisitableObjs(int3 pos, bool verbose = true) const;
	std::vector<const CGObjectInstance *> getAllVisitableObjs() const;
	std::vector<const CGObjectInstance *> getFlaggableObjects(int3 pos) const;
	const CGObjectInstance * getTopObj(int3 pos) const override;
	const IMarket * getMarket(ObjectInstanceID objid) const;

	//map

	int3 guardingCreaturePosition (int3 pos) const override;
	std::vector<const CGObjectInstance*> getGuardingCreatures (int3 pos) const override;
	bool isTileGuardedUnchecked(int3 tile) const override;
	const TerrainTile * getTile(int3 tile, bool verbose = true) const override;
	newHorizonsGovernors::ProjectState getGovernorProject(ObjectInstanceID town) const override;
	int getGovernorDevelopmentLevel(ObjectInstanceID target) const override;
	int getGovernorProjectRank(newHorizonsGovernors::ProjectType type, ObjectInstanceID target) const override;
	int getGovernorLastServiceDay(ObjectInstanceID town) const override;
	const TerrainTile * getTileUnchecked(int3 tile) const override;
	void getVisibleTilesInRange(FowTilesType &tiles, int3 pos, int radious, int3::EDistanceFormula distanceFormula = int3::DIST_2D) const;
	void calculatePaths(const std::shared_ptr<PathfinderConfig> & config) const override;
	/// The same search, begun but not carried out: for a caller that stops it once it knows enough.
	std::unique_ptr<CPathfinder> beginPaths(const std::shared_ptr<PathfinderConfig> & config) const;
	EDiggingStatus getTileDigStatus(int3 tile, bool verbose = true) const override;
	bool checkForVisitableDir(const int3 & src, const int3 & dst) const override;

	ObjectInstanceID getGovernorJurisdictionTown(const int3 & tile) const override;
	ObjectInstanceID getGovernorJurisdictionObject(ObjectInstanceID object) const override;
	std::vector<int3> getGovernorJurisdictionTiles(ObjectInstanceID town) const override;
	int getGovernorJurisdictionExpansion(ObjectInstanceID town) const override;
	bool canGovernorJurisdictionClaimNext(ObjectInstanceID town, ObjectInstanceID object) const override;

	//town

	int howManyTowns(PlayerColor Player) const;
	std::vector<const CGHeroInstance *> getAvailableHeroes(const CGObjectInstance * townOrTavern) const;
	std::string getTavernRumor(const CGObjectInstance * townOrTavern, const ITranslator * translator) const;
	EBuildingState canBuildStructure(const CGTownInstance *t, BuildingID ID) const;
	bool getTownInfo(const CGObjectInstance * town, InfoAboutTown & dest, const CGObjectInstance * selectedObject = nullptr) const;

	//from gs

	const TeamState *getTeam(TeamID teamID) const override;
	const TeamState *getPlayerTeam(PlayerColor color) const override;

	//teleport

	std::vector<ObjectInstanceID> getVisibleTeleportObjects(std::vector<ObjectInstanceID> ids, PlayerColor player)  const override;
	std::vector<ObjectInstanceID> getTeleportChannelEntrances(TeleportChannelID id, PlayerColor Player = PlayerColor::UNFLAGGABLE) const override;
	std::vector<ObjectInstanceID> getTeleportChannelExits(TeleportChannelID id, PlayerColor Player = PlayerColor::UNFLAGGABLE) const override;
	ETeleportChannelType getTeleportChannelType(TeleportChannelID id, PlayerColor player = PlayerColor::UNFLAGGABLE) const;
	bool isTeleportChannelImpassable(TeleportChannelID id, PlayerColor player = PlayerColor::UNFLAGGABLE) const override;
	bool isTeleportChannelBidirectional(TeleportChannelID id, PlayerColor player = PlayerColor::UNFLAGGABLE) const override;
	bool isTeleportChannelUnidirectional(TeleportChannelID id, PlayerColor player = PlayerColor::UNFLAGGABLE) const override;
	bool isTeleportEntrancePassable(const CGTeleport * obj, PlayerColor player) const override;

	//used for random spawns

	void getFreeTiles(std::vector<int3> &tiles, bool skipIfNearbyGuarded) const;
	void getTilesInRange(FowTilesType & tiles, const int3 & pos, int radius, ETileVisibility mode, std::optional<PlayerColor> player = std::optional<PlayerColor>(), int3::EDistanceFormula formula = int3::DIST_2D) const override;
	void getAllTiles(FowTilesType &tiles, std::optional<PlayerColor> player, int level, const std::function<bool(const TerrainTile *)> & filter) const override;

	void getAllowedSpells(std::vector<SpellID> &out, std::optional<ui16> level = std::nullopt) const;
};
