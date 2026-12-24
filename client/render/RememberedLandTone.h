/*
 * RememberedLandTone.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/Color.h"

/// The look of explored land that nobody watches now: most colour and about 40% of the brightness
/// are gone, with a slight shift to blue. The adventure map and the minimap share it.
namespace rememberedLandTone
{
/// Parts of 256.
constexpr int SATURATION = 97;
constexpr int RED = 143;
constexpr int GREEN = 151;
constexpr int BLUE = 169;

/// strength 255 gives the full tone, 0 leaves the colour as it is. Alpha is kept.
constexpr ColorRGBA apply(const ColorRGBA & color, int strength = 255)
{
	const int grey = (77 * color.r + 150 * color.g + 29 * color.b) / 256;
	const auto channel = [grey, strength](int value, int brightness)
	{
		const int toned = (grey * 256 + (value - grey) * SATURATION) * brightness / (256 * 256);
		return static_cast<uint8_t>(value + (toned - value) * strength / 255);
	};
	return ColorRGBA(channel(color.r, RED), channel(color.g, GREEN), channel(color.b, BLUE), color.a);
}
}
