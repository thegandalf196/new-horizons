/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "SpellForecast.h"
#include "../../lib/battle/BattleHex.h"
#include "../../lib/constants/EntityIdentifiers.h"

#include <utility>
#include <vector>

namespace horizonsCombat
{
struct StackOutlook;

/// A place to walk past, and what stepping on it stops or harms.
struct TrapHex
{
	BattleHex hex;
	const StackOutlook * walker;
};

/// The hexes enemies on foot are about to enter on their way to their prey, dearest walker first.
std::vector<TrapHex> trapHexes(const CPlayerBattleCallback & battle, const RoundOutlook & outlook);
/// The aims of one spell worth a forecast, in the shape its cast expects. They still have to be legal.
/// Shown is the strength shownStrength gives for the spell.
std::vector<battle::Target> spellAims(const CPlayerBattleCallback & battle, const RoundOutlook & outlook,
	const CGHeroInstance & hero, const CSpell & spell, const spells::Mechanics & mechanics, double shown);
/// The magic Purify should lift around that hex, as its action has to name it.
std::vector<std::pair<int32_t, SpellID>> purifyChoices(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, BattleHex centre);
}
