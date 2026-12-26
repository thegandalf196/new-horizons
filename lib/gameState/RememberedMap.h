/*
 * RememberedMap.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "RememberedObjects.h"
#include "../callback/CGameInfoCallback.h"
#include "../mapping/MapTilesStorage.h"
#include "../mapping/TerrainTile.h"

/// The map as one team knows it: the live map, except where the team remembers something else or does
/// not see who stands there. It answers questions about tiles, objects and guards in place of the
/// game state, so a route search given this map finds the ways the team believes in.
/// See docs/developers/Fog_Of_War.md.
///
/// It holds only the tiles that differ, and follows every pack like RememberedObjects, which owns it.
class DLL_LINKAGE RememberedMap final : public CGameInfoCallback
{
public:
	using CGameInfoCallback::getGuardingCreatures;

	RememberedMap(CGameState & gs, TeamID team, const RememberedObjects::Records & records, const RememberedObjects::StandIns & standIns);
	~RememberedMap();
	RememberedMap(const RememberedMap &) = delete;
	RememberedMap & operator=(const RememberedMap &) = delete;

	CGameState & gameState() override { return gs; }
	const CGameState & gameState() const override { return gs; }

	const TerrainTile * getTile(int3 tile, bool verbose = true) const override;
	const TerrainTile * getTileUnchecked(int3 tile) const override;
	const CGObjectInstance * getObj(ObjectInstanceID id, bool verbose = true) const override;
	const CGObjectInstance * getObjInstance(ObjectInstanceID id) const override;
	int3 guardingCreaturePosition(int3 tile) const override;
	std::vector<const CGObjectInstance *> getGuardingCreatures(int3 tile) const override;
	bool isTileGuardedUnchecked(int3 tile) const override;
	bool checkForVisitableDir(const int3 & src, const int3 & dst) const override;
	std::vector<int3> getHoles() const override;
	EDiggingStatus getTileDigStatus(int3 tile, bool verbose = true) const override;

	/// Every object the team knows, in the order of their numbers.
	std::vector<const CGObjectInstance *> getObjects() const;

	/// Build everything anew.
	void restart();
	/// The objects or the sight changed on these tiles. True when the revision of the memory has to change:
	/// somebody appeared or went out of sight, the records changed, or tiles given out before are freed now.
	bool follow(const std::vector<int3> & changed, const std::vector<int3> & seenOrLost, bool alreadyDifferent);
	/// The records changed: look at all tiles they cover, before and now.
	void followRecords();
	/// How many tiles and hidden heroes differ from a map built anew. For the developer check.
	size_t countErrors() const;

private:
	struct Known;
	/// A tile that the team knows otherwise than it is.
	struct Patch
	{
		TerrainTile tile;
		bool guards = false; ///< More than heroes and boats differ, so a guard may.

		bool sameObjects(const Patch & other) const
		{
			return tile.visitableObjects == other.tile.visitableObjects && tile.blockingObjects == other.tile.blockingObjects;
		}
	};

	/// The object as the team last saw it, if that is not what it is now.
	const CGObjectInstance * lastSeen(ObjectInstanceID id) const;
	bool isHidden(const CGObjectInstance & object) const;
	void refresh(const int3 & tile);
	void markGuards(const int3 & tile, int change);
	std::optional<Patch> compare(const int3 & tile) const;

	CGameState & gs;
	const TeamID team;
	const RememberedObjects::Records & records;
	const RememberedObjects::StandIns & standIns;
	std::set<ObjectInstanceID> hidden; ///< heroes and boats out of the team's sight
	std::map<int3, Patch> patches;
	/// Patches no longer needed. A search kept under the same revision may still hold their tiles.
	std::vector<std::map<int3, Patch>::node_type> retired;
	MapTilesStorage<uint8_t> patched; ///< 1 where there is a patch
	MapTilesStorage<uint8_t> nearGuardChange; ///< how many patches with other guards touch the tile
	MapTilesStorage<uint8_t> remembered; ///< 1 where a remembered object stood
	std::vector<int3> rememberedTiles;
};
