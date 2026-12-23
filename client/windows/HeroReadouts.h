/*
 * HeroReadouts.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include <string>

class CGHeroInstance;

/// Values and right-click texts of the New Horizons hero readouts (experience bar
/// and the Leadership, Regen, Movement and Vision cells). The hero window and the
/// hero exchange window both show them; this is the one place that words them.
namespace heroReadouts
{
struct Experience
{
	std::string value; // progress within the current level, "400 / 3720"
	double progress = 0.0;
	std::string help;
};

struct Cell
{
	std::string value;
	std::string growth; // green "+N" shown after the value, empty if none
	std::string help;
};

struct Movement : Cell
{
	std::string label; // "Movement" or "Sea Movement"
	std::string icon;
};

/// Whether the hero has New Horizons development (growth, Leadership, Siege or perks)
/// to show; heroes without it keep the original hero and exchange layouts.
bool hasNewHorizonsView(const CGHeroInstance & hero);
/// False in a No Leadership match: readouts omit Leadership entirely.
bool showsLeadership(const CGHeroInstance * hero);

/// A primary skill column: value, the saved per-level growth ("+N", only when
/// `withGrowth`) and the right-click text. Without a growth view the text is the
/// original description of the skill.
Cell primary(const CGHeroInstance & hero, int skill, bool withGrowth);
Experience experience(const CGHeroInstance & hero);
/// Leadership including the Authority rank, with its next-level growth; "--" when the hero has none.
Cell leadership(const CGHeroInstance & hero);
Cell manaRegeneration(const CGHeroInstance & hero);
Movement movement(const CGHeroInstance & hero);
Cell vision(const CGHeroInstance & hero);
}
