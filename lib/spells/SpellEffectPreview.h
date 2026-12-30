/*
 * SpellEffectPreview.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../../Global.h"
#include <cstdint>
#include <optional>
#include <string>

class CSpell;
class CGHeroInstance;
class CBattleInfoCallback;

namespace newHorizonsMagic
{
/// Coefficients of the few spells that take neither that of direct damage nor that of numerical effects.
struct PreviewDamageCoefficients
{
	int32_t statusDamage = 10000; ///< Poison and Pandemonium
	int32_t healingByDamageSpell = 10000; ///< the allies of Nature's Wrath
};
/// Target-independent, read-only current-caster effect. No probabilities are rolled.
struct DLL_LINKAGE SpellEffectPreview
{
	struct Quantity
	{
		int64_t value = 0;
		int32_t scale = 1;
		std::string unitKey;
		auto operator<=>(const Quantity &) const = default;
	};
	std::string labelKey;
	std::string compactLabelKey;
	std::optional<Quantity> primary;
	std::optional<Quantity> secondary;
	std::string qualificationKey;
	std::string narrowLabelKey;
	auto operator<=>(const SpellEffectPreview &) const = default;
};

/// No battle construction, target enumeration, RNG, resource spending or mutation.
DLL_LINKAGE SpellEffectPreview spellEffectPreview(const CGHeroInstance & hero,
	const CSpell & spell, const CBattleInfoCallback * battle = nullptr);
}
