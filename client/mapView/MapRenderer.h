/*
 * MapRenderer.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "GovernorBorderOverlay.h"

#include "../../lib/int3.h"
#include "../../lib/Point.h"
#include "../../lib/Rect.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/gameState/SightWatch.h"

class ObjectInstanceID;
class CGObjectInstance;

class CAnimation;
class IImage;
class Canvas;
class IMapRendererContext;
struct CGPath;
struct NeighborTilesInfo;
enum class EImageBlitMode : uint8_t;

class MapTileStorage
{
	using TerrainAnimation = std::array<std::shared_ptr<CAnimation>, 4>;
	std::vector<TerrainAnimation> animations;

	/// Memo for groupCount(), which walks CAnimation::size() - a map lookup each. Depends only on
	/// the loaded animations, so it is computed once per key. -1 means "not yet known".
	using GroupCounts = std::array<std::vector<int>, 4>;
	std::vector<GroupCounts> groupCounts;

	int computeGroupCount(size_t fileIndex, size_t rotationIndex, size_t imageIndex) const;

public:
	explicit MapTileStorage(size_t capacity);
	/// preloadAllFrames materialises every frame right away. Used for palette-animated terrain,
	/// whose frames are generated on demand and stall the frame that scrolls a tile into view.
	void load(size_t index, const AnimationPath & filename, EImageBlitMode blitMode, bool preloadAllFrames = false);
	std::shared_ptr<IImage> find(size_t fileIndex, size_t rotationIndex, size_t imageIndex, size_t groupIndex = 0);
	int groupCount(size_t fileIndex, size_t rotationIndex, size_t imageIndex);
};

class MapRendererTerrain
{
	MapTileStorage storage;

public:
	MapRendererTerrain();

	uint8_t checksum(IMapRendererContext & context, const int3 & coordinates);
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates);
};

class MapRendererRiver
{
	MapTileStorage storage;

public:
	MapRendererRiver();

	uint8_t checksum(IMapRendererContext & context, const int3 & coordinates);
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates);
};

class MapRendererRoad
{
	MapTileStorage storage;

public:
	MapRendererRoad();

	uint8_t checksum(IMapRendererContext & context, const int3 & coordinates);
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates);
};

class MapRendererObjects
{
	std::map<AnimationPath, std::shared_ptr<CAnimation>> animations;
	mutable std::map<ImagePath, std::shared_ptr<IImage>> images;

	/// Everything the checksum needs to know about one object in one animation group:
	/// whether it animates at all, and how large its sprite is.
	struct ObjectChecksumInfo
	{
		bool baseAnimated = false;
		bool flagAnimated = false;
		Point baseDimensions = Point(0, 0);
		Point flagDimensions = Point(0, 0);
	};

	/// Memo for the above, valid for a single update pass only: the answer costs a string-keyed
	/// animation lookup plus an image, and is asked once per tile the object covers, every frame.
	/// Cleared by prepareFrame(), and nothing it depends on can change within a pass.
	/// Keyed by object and animation group, packed into one integer.
	std::unordered_map<uint64_t, ObjectChecksumInfo> checksumInfoCache;

	/// The base, flag and overlay images an object contributes this pass, in draw order. Resolving
	/// them costs four lookups and is asked once per tile it covers. Cleared by prepareFrame().
	using ObjectImages = std::array<std::shared_ptr<IImage>, 3>;
	std::unordered_map<int32_t, ObjectImages> renderImageCache;

	const ObjectImages & getObjectImages(IMapRendererContext & context, const CGObjectInstance * object);

	const ObjectChecksumInfo & getChecksumInfo(IMapRendererContext & context, const CGObjectInstance * object, size_t groupIndex);

	std::shared_ptr<CAnimation> getBaseAnimation(const CGObjectInstance * obj);
	std::shared_ptr<CAnimation> getFlagAnimation(const CGObjectInstance * obj);
	std::shared_ptr<CAnimation> getOverlayAnimation(const CGObjectInstance * obj);

	std::shared_ptr<CAnimation> getAnimation(const AnimationPath & filename, bool generateMovementGroups, bool enableOverlay);
	std::shared_ptr<IImage> getImage(const ImagePath & filename) const;

	std::shared_ptr<IImage> getImageToRender(const IMapRendererContext & context, const CGObjectInstance * obj, const std::shared_ptr<CAnimation> & animation) const;

	void renderImage(IMapRendererContext & context, Canvas & target, const int3 & coordinates, const CGObjectInstance * object, const std::shared_ptr<IImage> & image, double transparencyFactor = 1.0);
	void renderObject(IMapRendererContext & context, Canvas & target, const int3 & coordinates, const CGObjectInstance * obj, double transparencyFactor = 1.0);

	/// transparency of the second, always-on-top copy of the active hero
	static constexpr double activeHeroTransparency = 0.5;
public:
	/// Must be called once per update pass before any checksum() call
	void prepareFrame();

	uint8_t checksum(IMapRendererContext & context, const int3 & coordinates);
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates);
};

class MapRendererBorder
{
	std::shared_ptr<CAnimation> animation;

	size_t getIndexForTile(IMapRendererContext & context, const int3 & coordinates);

public:
	MapRendererBorder();

	uint8_t checksum(IMapRendererContext & context, const int3 & coordinates);
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates);
};

class MapRendererFow
{
	std::shared_ptr<CAnimation> fogOfWarFullHide;
	std::shared_ptr<CAnimation> fogOfWarPartialHide;

public:
	MapRendererFow();

	/// Both take the neighbour visibility that the caller has already computed - it costs
	/// eight visibility queries and the caller needs it anyway to reach this point.
	uint8_t checksum(IMapRendererContext & context, const int3 & coordinates, const NeighborTilesInfo & neighborInfo);
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates, const NeighborTilesInfo & neighborInfo);

	/// Shape of the shroud over a tile next to open land: opaque where the tile is hidden.
	void renderEdge(Canvas & target, int bitmapID) const;
};

/// Darkens explored land that nobody watches now. The border to the watched land has the ragged
/// shape of the shroud. Route arrows and overlays are drawn afterwards and stay bright.
class MapRendererRememberedLand
{
	/// Tiles are drawn here first. Always a surface: a GPU target cannot take the colour out of what it holds.
	/// It has room for many tiles, because each copy from a surface to the GPU is a slow upload of its own.
	std::unique_ptr<Canvas> sheet;
	int tilesInSheet = 0;
	std::map<int, std::unique_ptr<Canvas>> masks; ///< by shroud bitmap, of the current scaling factor
	int scalingFactor = 0;
	std::optional<TeamSight> sight; ///< of this frame, nothing when remembered land is not told apart

	const Canvas & getMask(const MapRendererFow & shroud, int bitmapID, std::unique_ptr<Canvas> & temporary);

public:
	/// Value of the checksum for a tile without this layer
	static constexpr uint8_t NONE = 0xff;

	MapRendererRememberedLand();
	~MapRendererRememberedLand();

	void prepareFrame(IMapRendererContext & context);

	/// The tile keeps its colours. True for all of them when remembered land is not told apart.
	bool isWatched(const int3 & coordinates) const;

	/// shroudInfo: neighbour visibility of a tile that is not explored itself, or nullptr
	uint8_t checksum(const int3 & coordinates, const NeighborTilesInfo * shroudInfo) const;

	static constexpr int SHEET_SIDE = 16; ///< tiles in a row and in a column of the sheet
	static constexpr int SHEET_CAPACITY = SHEET_SIDE * SHEET_SIDE;

	/// Place of a tile in the sheet, in unscaled pixels
	static Rect getSheetArea(int index);

	/// Canvas that takes the land of the next tile, for darken() to finish.
	Canvas addTile();
	void darken(const MapRendererFow & shroud, Canvas & tile, uint8_t tileChecksum);

	/// The rows of the sheet in use. Empties it for the next tiles.
	Canvas takeSheet();
};

class MapRendererPath
{
	std::shared_ptr<CAnimation> pathNodes;

	/// Frame-scoped snapshot of the hero path, refreshed by prepareFrame(). Resolving it costs
	/// three lookups plus a linear scan, otherwise repeated for every visible tile every frame.
	const CGPath * cachedPath = nullptr;
	/// Sorted coordinates of cachedPath, for rejecting the vast majority of tiles in
	/// logarithmic time instead of scanning the whole node list
	std::vector<int3> cachedPathTiles;

	size_t selectImageReachability(bool reachableToday, size_t imageIndex);
	size_t selectImageCross(bool reachableToday, const int3 & curr);
	size_t selectImageArrow(bool reachableToday, const int3 & curr, const int3 & prev, const int3 & next);
	size_t selectImage(IMapRendererContext & context, const int3 & coordinates);

public:
	MapRendererPath();

	/// Must be called once per frame before any checksum() or renderTile() call
	void prepareFrame(IMapRendererContext & context);

	uint8_t checksum(IMapRendererContext & context, const int3 & coordinates);
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates);
};

class MapRendererOverlay
{
	std::shared_ptr<IImage> imageGrid;
	std::shared_ptr<IImage> imageVisitable;
	std::shared_ptr<IImage> imageBlocked;
	std::shared_ptr<IImage> imageSpellRange;
	std::shared_ptr<IImage> imageEvent;
	std::shared_ptr<IImage> imageGrail;

	int3 grailPos;
public:
	MapRendererOverlay();

	uint8_t checksum(IMapRendererContext & context, const int3 & coordinates);
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates);
};

class MapRenderer
{
	MapRendererTerrain rendererTerrain;
	MapRendererRiver rendererRiver;
	MapRendererRoad rendererRoad;
	MapRendererBorder rendererBorder;
	MapRendererFow rendererFow;
	MapRendererRememberedLand rendererRememberedLand;
	MapRendererObjects rendererObjects;
	MapRendererPath rendererPath;
	MapRendererOverlay rendererOverlay;
	GovernorBorderOverlay governorBorder;

	void renderLand(IMapRendererContext & context, Canvas & target, const int3 & coordinates);
	/// The border, and what a weekly structure at the edge of the map shows on it
	void renderBeyondEdge(IMapRendererContext & context, Canvas & target, const int3 & coordinates);

public:
	using TileChecksum = std::array<uint8_t, 10>;

	/// Refreshes state that is constant for the whole frame. Must be called before the
	/// per-tile getTileChecksum() / renderTile() calls of that frame.
	void prepareFrame(IMapRendererContext & context);

	TileChecksum getTileChecksum(IMapRendererContext & context, const int3 & coordinates);

	/// Whether the tile with this checksum is land that nobody watches now
	static bool isRememberedLand(const TileChecksum & checksum);

	/// Adds the land of a remembered tile to the sheet, which has room for
	/// MapRendererRememberedLand::SHEET_CAPACITY tiles until takeRememberedLand() empties it.
	void drawRememberedLand(IMapRendererContext & context, const int3 & coordinates, const TileChecksum & checksum);
	Canvas takeRememberedLand();

	/// rememberedLand: the land of a remembered tile, taken from the sheet. Null for other tiles.
	void renderTile(IMapRendererContext & context, Canvas & target, const int3 & coordinates, const Canvas * rememberedLand);
};
