/*
 * HeroPerkSlotPresentation.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../../lib/Color.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>

class CGHeroInstance;

/// A perk that works only while an item is worn: green where a learned perk is gold or plain.
namespace lentPerkLook
{
inline constexpr ColorRGBA FRAME(96, 184, 72);
inline constexpr ColorRGBA FILL(96, 184, 72, 28);
inline constexpr ColorRGBA NAME(120, 216, 96);

/// Says which item lends the perk and that the perk takes no slot.
std::string explanation(const CGHeroInstance & hero, const std::string & perkId);
}

/// One of the three perk slots beside a learned Skill, as the hero window and the
/// hero exchange window show it. Presentation only: reading a slot never changes state.
struct HeroPerkSlotView
{
	bool shown = false; // false for an empty skill row or a Skill without perks
	bool lent = false; // an item lends the perk shown here; the slot itself is still free
	std::optional<std::string> icon; // animation of the selected or lent perk, if any
	/// Middle, upper and lower caption line. A learned perk has a one-line name, or a longer name split over
	/// the upper and lower line. A lent perk has its name in the first two and the state of the slot in the lower.
	std::array<std::string, 3> captions;
	std::string text; // right-click text
	std::string hint; // one line for the status bar
	std::string details;
};

/// Slot `ability` (0..2) of the hero's learned Skill at `skillIndex` in hero.secSkills.
HeroPerkSlotView heroPerkSlotView(const CGHeroInstance & hero, std::size_t skillIndex, std::size_t ability);
