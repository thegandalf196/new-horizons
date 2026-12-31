/*
 * TranslucentPixel.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// Color and opacity of a pixel: red, green, blue, alpha. The color is not multiplied by the alpha.
using TranslucentPixel = std::array<uint8_t, 4>;

/// Lays one pixel over another that may itself be transparent, so that a shadow drawn on an empty picture stays a shadow.
inline TranslucentPixel layOver(const TranslucentPixel & over, const TranslucentPixel & under)
{
	const uint32_t overWeight = over[3] * 255u;
	const uint32_t underWeight = under[3] * (255u - over[3]);
	const uint32_t weight = overWeight + underWeight;
	if(weight == 0)
		return {};

	TranslucentPixel result{};
	for(std::size_t i = 0; i < 3; ++i)
		result[i] = static_cast<uint8_t>((over[i] * overWeight + under[i] * underWeight + weight / 2) / weight);
	result[3] = static_cast<uint8_t>((weight + 127) / 255);
	return result;
}
