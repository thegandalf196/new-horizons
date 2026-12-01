/*
 * Faction First Aid Tent recolouring, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class JsonNode;

/// Pure pixel steps for the faction Tents. They recolour the player's installed
/// original First Aid Tent at load time; the recipe holds only our colours,
/// placements and emblems, never original-derived pixels.
namespace supportTentArt
{
using RGB = std::array<int, 3>;

struct Pixels
{
	int width = 0;
	int height = 0;
	std::vector<uint8_t> rgba; // row-major, 4 bytes per pixel

	Pixels() = default;
	Pixels(int width, int height);
	bool contains(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }
	uint8_t * at(int x, int y) { return &rgba[(static_cast<size_t>(y) * width + x) * 4]; }
	const uint8_t * at(int x, int y) const { return &rgba[(static_cast<size_t>(y) * width + x) * 4]; }
};

/// One original def frame as palette indices, full frame size (margins included).
/// Indices 0-7 are the special palette (transparency, shadows, selection), drawn
/// by the engine with its own alpha rules; only indices 8 and above are body colours.
struct IndexedFrame
{
	int width = 0;
	int height = 0;
	std::vector<uint8_t> index; // row-major
	std::array<RGB, 256> palette{};
};

/// The body: every ordinary palette colour, opaque; all special indices transparent.
Pixels bodyPixels(const IndexedFrame & frame);
/// The shadow layer: the special shadow indices as black with the engine's shadow
/// alpha (25% border, 50% body, also below selection); everything else transparent.
Pixels shadowPixels(const IndexedFrame & frame);

struct Placement
{
	int left = 0;
	int top = 0;
	int width = 0;
	int height = 0;
};

struct FlagRows
{
	int top = 0;
	int bottom = 0; // exclusive
	int left = 0;
	std::vector<std::array<int, 2>> rightEdge; // (row, rightmost column) knots, linearly interpolated
};

struct FactionRecipe
{
	RGB clothMid{};
	RGB clothLight{};
	RGB trim{};
	RGB flag{};
	RGB inkLow{};
	RGB inkHigh{};
	bool keepIvoryCloth = false;
	std::vector<RGB> panels; // optional vertical cloth panels (Conflux)
	std::string emblem;      // our own emblem master, alpha coverage
};

struct Recipe
{
	std::array<Placement, 3> idlePlacements{};
	std::array<FlagRows, 2> deathRows{};
	std::array<Placement, 2> deathPlacements{};
	std::vector<FlagRows> edgeOnRows; // death poses 2-5: flag fill only
	double deathSlope = 0;
	FlagRows standingRows{};

	/// Throws std::runtime_error on malformed data.
	static Recipe fromJson(const JsonNode & config);
	static FactionRecipe factionFromJson(const JsonNode & config);
};

/// Cloth and piping recolour of one original pixel (alpha and shadow excluded).
RGB tint(const RGB & original, const FactionRecipe & faction);

/// Conflux-style panel colour for a cloth pixel at relative position `u` (0..1) across the cloth.
RGB panelColour(const RGB & original, const FactionRecipe & faction, double u);

/// Alpha coverage of an emblem master resampled into the given box.
std::vector<double> emblemCoverage(const Pixels & master, int width, int height, double slope);

/// Paint the body: recolour cloth, add the optional Conflux panels and repaint the flag with the emblem.
/// `stock` is the original body (alpha > 0 marks it); `group`/`frame` select the pose.
/// The result never covers a pixel outside the stock body, so shadow and transparent
/// pixels keep their special meaning in the separate shadow layer.
Pixels paintFrame(const Pixels & stock, const Recipe & recipe, const FactionRecipe & faction,
	const std::optional<Pixels> & emblem, int group, int frame);
}
