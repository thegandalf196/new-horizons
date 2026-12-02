/*
 * Faction First Aid Tent icons, part of VCMI / New Horizons.
 * Authors: listed in AUTHORS; GNU General Public License v2.0 or later.
 * See license.txt for the complete license.
 */
#pragma once

#include "SupportTentArt.h"

/// Pure steps for the faction Tent icons, composed at load time from the player's
/// installed original portraits and creature backgrounds; only our colours, polygon and framing are data.
namespace supportTentIconArt
{
using supportTentArt::Pixels;

struct FlagBox
{
	int left = 0;
	int top = 0;
	int width = 0;
	int height = 0;
};

/// Per-pixel consensus of one faction's creature portraits: the scenery shared by most of them.
/// `support` receives the share of portraits agreeing with each consensus pixel.
Pixels consensusBackdrop(const std::vector<Pixels> & portraits, std::vector<double> & support);

/// The stock picture scaled once by `scale` and cropped to width x height at (left, top) of the scaled picture:
/// bilinear when enlarging, area-averaged when reducing. Every pixel comes from the picture alone.
Pixels framedCrop(const Pixels & source, double scale, int left, int top, int width, int height);

/// Continue each row's scenery across masked runs by mirroring the nearest unmasked side.
void mirrorFill(Pixels & image, const std::vector<uint8_t> & fill);

/// Silhouette of the Tent in its original portrait: the recipe polygon, plus pixels within two of it
/// that differ from the neutral scenery, plus differing pixels in the recipe pole box.
std::vector<uint8_t> tentSilhouette(const Pixels & tent, const Pixels & neutralBackdrop,
	const std::vector<std::array<int, 2>> & polygon, const FlagBox & pole);

/// Recolour the Tent pixels (cloth, piping, Conflux panels) inside `mask`.
void recolourTent(Pixels & image, const std::vector<uint8_t> & mask, const supportTentArt::FactionRecipe & faction);

/// Paint the plain faction banner, with no symbol. Without `folds`: a flat flag inside the box (outermost pixels keep
/// the stock pole edge). With `folds` (the stock icon): its own banner right of the pole column is recoloured, shaded
/// by its folds, with any darker crest taking the light of the surrounding cloth.
void paintIconFlag(Pixels & image, const FlagBox & box, const supportTentArt::FactionRecipe & faction, const Pixels * folds);

/// Composite the recoloured Tent pixels over a finished backdrop; Tent pixels are never filled or blurred.
Pixels composite(const Pixels & backdrop, const Pixels & tent, const std::vector<uint8_t> & mask);

/// The opaque pixels 8-connected to the seed: the Tent alone in an icon that also shows other symbols.
std::vector<uint8_t> connectedBody(const Pixels & image, int seedX, int seedY);

/// Replace the masked pixels by their own luma grey, so warm-toned cloth takes the faction cloth ramp
/// like the battle Tent's neutral cloth does.
void neutraliseCloth(Pixels & image, const std::vector<uint8_t> & mask);
}
