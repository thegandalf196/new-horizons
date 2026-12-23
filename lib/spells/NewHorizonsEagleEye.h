/*
 * NewHorizonsEagleEye.h, part of VCMI engine
 * License: GNU General Public License v2 or later; see license.txt
 */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include <optional>
#include <string_view>
#include <vector>

class CGHeroInstance;

namespace newHorizonsEagleEye
{
constexpr std::string_view SKILL_ID = "new-horizons:learning";
constexpr std::string_view PERK_ID = "new-horizons:learning.eagleEye";

DLL_LINKAGE bool enabled(const CGHeroInstance * hero);
/// Highest spell level that a worn item teaches after a victory; 0 without such an item.
DLL_LINKAGE int32_t itemLevelLimit(const CGHeroInstance * hero);
/// The perk or a worn item teaches the hero spells of a defeated hero.
DLL_LINKAGE bool learns(const CGHeroInstance * hero);
/// Ordered accepted enemy HERO_SPELL history. No RNG or learning mutation.
/// The perk teaches every eligible spell, highest level first; ties keep the earliest cast.
/// An item alone teaches only the first of them within its level limit.
DLL_LINKAGE std::vector<SpellID> selectSpells(const CGHeroInstance * hero,
	const std::vector<SpellID> & enemyHeroCasts);
DLL_LINKAGE std::optional<SpellID> selectSpell(const CGHeroInstance * hero,
	const std::vector<SpellID> & enemyHeroCasts);
}
