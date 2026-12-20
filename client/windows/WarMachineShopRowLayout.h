/*
 * WarMachineShopRowLayout.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../../lib/Point.h"
#include "../../lib/entities/artifact/CArtifact.h"

/// Pure layout of one War Machine shop row: which "artifact" frame shows the
/// offered machine and where the Gold coin and its price sit.
namespace warMachineShopRow
{
/// The machine's own frame in the "artifact" animation. Mod artifacts are
/// registered after the original frames, so their frame is not their id.
inline int32_t iconFrame(const CArtifact & artifact)
{
	return artifact.getIconIndex();
}

/// A RESOURCE.DEF frame is 32x32.
constexpr int COIN_SIZE = 32;
/// Space between the coin and the first digit of the price.
constexpr int PRICE_GAP = 4;
/// Offsets inside the 92 px row content block.
constexpr int COIN_TOP = 36;
constexpr int PRICE_TOP = 44;
/// Where the availability line below the price starts.
constexpr int AVAILABILITY_TOP = 68;

struct PriceLayout
{
	Point coin;
	Point price;
};

/// The coin starts at the row's label column; the price starts after it.
inline PriceLayout priceLayout(int labelLeft, int contentTop)
{
	return {Point(labelLeft, contentTop + COIN_TOP), Point(labelLeft + COIN_SIZE + PRICE_GAP, contentTop + PRICE_TOP)};
}
}
