/*
 * HeroSpellCastContext, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once
#include "../../Global.h"
#include "../bonuses/BonusCustomTypes.h"
#include <cstdint>
#include <optional>
class CGHeroInstance;
class CSpell;
class CBattleInfoCallback;
namespace newHorizonsMagic
{
/// Caster-side deterministic scalar inputs; no recipient lookup or cast execution.
struct DLL_LINKAGE HeroSpellCastContext
{
	int32_t arcaneFocus = 0;
	int32_t consecrated = 0;
	int32_t counterpressure = 0;
	int32_t crossSchool = 0;
	int32_t grandFormula = 100;
	int32_t concentration = 0;
	int32_t kindling = 0; // basis points, preserves the 2.5% per-level cap
	int32_t componentBonusPercent() const;
	/// The same bonuses and Kindling as one sum, for rules where the bonuses to spell damage add.
	int32_t addedBasisPoints() const;
};
DLL_LINKAGE HeroSpellCastContext heroSpellCastContext(const CGHeroInstance & hero,
	const CSpell & spell, const CBattleInfoCallback & callback, bool concentrated = false,
	bool automaticHeroCast = false);
DLL_LINKAGE bool heroCastExtendAvailable(const CGHeroInstance & hero, const CSpell & spell,
	const CBattleInfoCallback & callback, int32_t effectLevel);
/// Rounds that items add to the helpful or to the harmful spells of the hero, for spells that last a number of rounds.
/// The subtype of bonuses for helpful or for harmful spells that fits the spell; none for a neutral spell.
DLL_LINKAGE std::optional<BonusSubtypeID> helpfulOrHarmful(const CSpell & spell);
DLL_LINKAGE int32_t itemDurationRounds(const CGHeroInstance & hero, const CSpell & spell, int32_t effectLevel);
/// Rounds that this cast lasts longer: the Extend Spell perk and items. Without a battle, items only.
DLL_LINKAGE int32_t heroCastExtraRounds(const CGHeroInstance & hero, const CSpell & spell,
	const CBattleInfoCallback * callback);
/// Governor-project Spell Power beyond the Brimstone Stormclouds' own defending-hero bonus.
DLL_LINKAGE int32_t brimstoneSpellPowerBonus(const CGHeroInstance & hero, const CBattleInfoCallback & callback);
}
