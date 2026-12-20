/*
 * Faction First Aid Tent frame layers, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#pragma once

#include "SupportTentArt.h"

/// Splits an original def frame into the body the recipe paints and the engine's shadow layer.
namespace supportTentArt
{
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
/// Clears every painted pixel outside the body, so the shadow layer keeps its meaning there.
void clipToBody(Pixels & painted, const Pixels & body);
}
