/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../GameConstants.h"
#include "../int3.h"
#include "CRmgTemplate.h"
#include "MapRichness.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

class CMap;
class RmgMap;

/// Random maps whose sides cannot reach each other: two lands without any way between them. The border is
/// closed for Fly and Dimension Door by the protected adventure barriers of the map
/// (NewHorizonsProtectedMobility.h), and every generated map is checked before it is used.
namespace rmg
{
using LandId = int;

/// What the template promises to one land.
struct DLL_LINKAGE LandContents
{
	int towns = 0;
	std::map<GameResID, int> mines;

	bool operator==(const LandContents & other) const = default;
};

/// Why a map must not be used.
struct DLL_LINKAGE LandFault
{
	enum class Kind
	{
		WATER, ///< a boat or Water Walk could go around the border
		TELEPORT, ///< a teleporter joins the lands, or a gate whose pair is not known yet
		BORDER_GAP, ///< a step from one land to the other that no barrier stops
		WALK, ///< a way on foot from one land to the other
		NO_START, ///< a land without the town of its player
		CUT_OFF, ///< a town or mine that its own side cannot reach
		MISSING ///< fewer towns or mines than the template promises
	};
	Kind kind;
	std::string details;
};

/// Which land every tile belongs to.
class DLL_LINKAGE SealedLands
{
	int3 size;
	std::vector<LandId> tiles;
	std::map<LandId, LandContents> promised;

	size_t index(const int3 & tile) const;
	std::optional<LandFault> crossingFault(const CMap & map) const;
	std::optional<LandFault> walkingFault(const CMap & map) const;
	std::optional<LandFault> contentsFault(const CMap & map) const;

public:
	/// Zones joined by real links form a land. Links that only shape the layout join nothing.
	static std::map<TRmgTemplateZoneId, LandId> landsOf(const CRmgTemplate & source);
	static std::map<LandId, LandContents> contentsOf(const CRmgTemplate & source, const MapRichness & richness = {}, int seed = 0);
	/// Throws unless the template has two lands with one player each, one level and no water.
	static void validateTemplate(const CRmgTemplate & source);

	/// Must be made while the generator still knows the zone of every tile.
	SealedLands(const RmgMap & map, const CRmgTemplate & source, int seed);
	SealedLands(const int3 & size, std::vector<LandId> landOfTile, std::map<LandId, LandContents> promised);

	LandId landAt(const int3 & tile) const { return tiles[index(tile)]; }
	/// Every tile that touches the other land, also at a corner.
	std::vector<int3> borderTiles() const;
	/// Looks at the finished map as it is, not at what the generator meant to build. Guards and objects
	/// that can be visited count as open ground.
	std::optional<LandFault> findFault(const CMap & map) const;
};

/// True when the barriers of the map leave no way from one tile to the other on foot, by teleporter or in flight.
DLL_LINKAGE bool sealedApart(const CMap & map, const int3 & from, const int3 & to);
}
