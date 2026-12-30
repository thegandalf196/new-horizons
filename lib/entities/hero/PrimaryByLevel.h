/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../GameConstants.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

class JsonNode;
class CGHeroInstance;
struct Bonus;

namespace newHorizonsHeroes
{
/// A specialty that adds Primary Attribute points as its hero gains levels: so many points on
/// every level that levelStep divides. The points follow from the hero's level and are never
/// stored, so a hero who starts above level 1 has them too.
struct DLL_LINKAGE PrimaryByLevel
{
	int levelStep = 1;
	/// Attack, Defense, Spell Power, Knowledge.
	std::array<int, GameConstants::PRIMARY_SKILLS> perStep{};

	std::array<int, GameConstants::PRIMARY_SKILLS> at(int level) const;
	/// "+1 Spell Power and +1 Knowledge" for one step.
	std::string gainText() const;
	/// Sentence with the rule and what the hero has at this level.
	std::string description(int level) const;
	bool operator==(const PrimaryByLevel &) const = default;
};

/// Reads {"levelStep": n, "primaryPerStep": [A, D, SP, K]}; throws on anything else.
DLL_LINKAGE PrimaryByLevel parsePrimaryByLevel(const JsonNode & row);
/// The rule that this hero's captured specialty has, or nothing.
DLL_LINKAGE const PrimaryByLevel * primaryByLevel(const CGHeroInstance & hero);
/// A hero's creatures receive its Attack and Defense by inheriting the bonuses that make them up.
/// The points of this rule are no bonus of the hero, so its creatures get them from these. The
/// hero itself does not count them.
std::vector<std::shared_ptr<Bonus>> primaryByLevelArmyBonuses(const CGHeroInstance & hero);
}
