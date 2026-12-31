/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/Point.h"

class CGHeroInstance;
class CIntObject;
namespace newHorizonsHeroes
{
struct ChampionClass;
}

/// How champion classes look and read, alike in every window that shows them.
namespace championClassPresentation
{
/// The two sizes in which the pictures are painted: "<icon>_32" and "<icon>_44".
enum class IconSize
{
	SMALL = 32,
	LARGE = 44
};

/// The picture of the class, or a stock picture while it is not painted.
std::shared_ptr<CIntObject> icon(const newHorizonsHeroes::ChampionClass & champion, const Point & position, IconSize size, bool dimmed = false);
std::string name(const newHorizonsHeroes::ChampionClass & champion);
/// The passive in full words.
std::string description(const newHorizonsHeroes::ChampionClass & champion);
/// Name and passive, in the form of the game's help texts.
std::string help(const newHorizonsHeroes::ChampionClass & champion);
/// "At level 15" for heroes who have not chosen, otherwise whether this class was taken.
std::string state(const CGHeroInstance & hero, const newHorizonsHeroes::ChampionClass & champion);
}
