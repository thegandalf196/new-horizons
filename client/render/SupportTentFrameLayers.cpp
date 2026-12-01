/*
 * Faction First Aid Tent frame layers, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#include "StdInc.h"
#include "SupportTentFrameLayers.h"

#include <algorithm>

namespace supportTentArt
{
namespace
{
constexpr int SPECIAL_COLOURS = 8;

/// The engine's special-palette shadow alphas: indices 1 and 7 are a shadow border (25%),
/// 4 and 6 a shadow body (50%); 2 and 3 only where the palette still carries their marker colours.
int shadowAlpha(const IndexedFrame & frame, uint8_t index)
{
	switch(index)
	{
		case 1: case 7: return 64;
		case 4: case 6: return 128;
		case 2: return frame.palette[2] == RGB{255, 100, 255} ? 64 : 0;
		case 3: return frame.palette[3] == RGB{255, 50, 255} ? 128 : 0;
		default: return 0;
	}
}
}

Pixels bodyPixels(const IndexedFrame & frame)
{
	Pixels result(frame.width, frame.height);
	for(int y = 0; y < frame.height; ++y)
		for(int x = 0; x < frame.width; ++x)
		{
			const auto index = frame.index[static_cast<size_t>(y) * frame.width + x];
			if(index < SPECIAL_COLOURS)
				continue;
			const auto & c = frame.palette[index];
			auto * p = result.at(x, y);
			p[0] = static_cast<uint8_t>(c[0]); p[1] = static_cast<uint8_t>(c[1]); p[2] = static_cast<uint8_t>(c[2]); p[3] = 255;
		}
	return result;
}

Pixels shadowPixels(const IndexedFrame & frame)
{
	Pixels result(frame.width, frame.height);
	for(int y = 0; y < frame.height; ++y)
		for(int x = 0; x < frame.width; ++x)
		{
			const auto index = frame.index[static_cast<size_t>(y) * frame.width + x];
			const int alpha = index < SPECIAL_COLOURS ? shadowAlpha(frame, index) : 0;
			result.at(x, y)[3] = static_cast<uint8_t>(alpha);
		}
	return result;
}

void clipToBody(Pixels & painted, const Pixels & body)
{
	for(int y = 0; y < body.height; ++y)
		for(int x = 0; x < body.width; ++x)
			if(body.at(x, y)[3] == 0)
				std::fill_n(painted.at(x, y), 4, 0);
}
}
