/*
 * HeroPerkSlotPresentation.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>

class CGHeroInstance;

/// One of the three perk slots beside a learned Skill, as the hero window and the
/// hero exchange window show it. Presentation only: reading a slot never changes state.
struct HeroPerkSlotView
{
	bool shown = false; // false for an empty skill row or a Skill without perks
	std::optional<std::string> icon; // animation of the selected perk, if any
	/// Up to three caption lines: a one-line name, or a two-word name split over lines 2 and 3.
	std::array<std::string, 3> captions;
	std::string text; // right-click text
	std::string hint; // one line for the status bar
	std::string details;
};

/// Slot `ability` (0..2) of the hero's learned Skill at `skillIndex` in hero.secSkills.
HeroPerkSlotView heroPerkSlotView(const CGHeroInstance & hero, std::size_t skillIndex, std::size_t ability);
