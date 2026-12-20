/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../bonuses/BonusCustomTypes.h"
#include "../../bonuses/BonusEnum.h"

VCMI_LIB_NAMESPACE_BEGIN

/// The three ordinary Resistances. Values are whole basis points (100 = one
/// percentage point), because existing sources are fractional percentages.
/// This module is pure arithmetic: it reads no game state and no bonus tree.
namespace resistance
{
enum class Kind : uint8_t
{
	MELEE,
	RANGED,
	MAGIC
};

constexpr int32_t FULL_BASIS_POINTS = 10000;
/// Cap on effective Resistance. It is not a floor on final damage.
constexpr int32_t EFFECTIVE_CAP_BASIS_POINTS = 5000;

/// One contribution. Contributions are never altered by the cap; removing one
/// and resolving again from the remainder is how expiry is expressed.
struct Source
{
	BonusSource sourceType = BonusSource::OTHER;
	BonusSourceID sourceId;
	/// Player-facing name of the source, already translated by the collector.
	std::string label;
	int32_t basisPoints = 0;
	/// Depends on one attack or on the battlefield, so it is excluded from the
	/// value a creature normally displays.
	bool situational = false;

	bool operator==(const Source &) const = default;
};

/// What combat applies and what the interface explains, from one resolution.
struct Breakdown
{
	Kind kind = Kind::MELEE;
	std::vector<Source> sources;
	/// Plain sum of every contribution; may be negative or above the cap.
	int64_t rawBasisPoints = 0;
	/// clamp(raw, 0, cap). This is the displayed statistic.
	int32_t effectiveBasisPoints = 0;
	/// Flat points removed after the cap for one damage instance.
	int32_t penetrationBasisPoints = 0;
	/// max(0, effective - penetration). The only value damage code reads.
	int32_t usedBasisPoints = 0;

	bool capped() const { return rawBasisPoints > effectiveBasisPoints; }
	bool operator==(const Breakdown &) const = default;
};

/// How Magic Resistance treats a hostile magical effect. An effect has exactly
/// one kind, so magnitude and duration are never both reduced.
enum class EffectKind : uint8_t
{
	/// Instant, until-activation and countdown effects; only immunity stops them.
	UNAFFECTED,
	/// A numeric penalty: the magnitude shrinks, the duration is kept.
	NUMERIC,
	/// A condition that is either present or absent: the duration shrinks.
	ON_OFF,
	/// Damage per tick shrinks as magical damage; the tick count is kept.
	DAMAGE_OVER_TIME
};

/// Rounding of a reduced magnitude. Every mode is symmetric around zero.
enum class MagnitudeRounding : uint8_t
{
	/// Drop the fraction. Exact for magnitudes already held in basis points.
	TOWARD_ZERO,
	/// Nearest whole unit, halves away from zero.
	NEAREST,
	/// NEAREST, but a non-zero magnitude never becomes zero. For small whole
	/// numbers such as Morale or Luck points.
	NEAREST_MINIMUM_ONE
};
}

VCMI_LIB_NAMESPACE_END
