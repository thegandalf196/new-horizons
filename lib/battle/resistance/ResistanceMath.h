/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceTypes.h"

#include <algorithm>

VCMI_LIB_NAMESPACE_BEGIN

/// Header-only on purpose: every function is small integer arithmetic that
/// combat, previews, AI and the interface must share bit for bit, and the
/// scalar ones are usable in constant expressions.
namespace resistance
{
namespace detail
{
constexpr uint64_t remainingBasisPoints(int32_t resistanceBasisPoints)
{
	return static_cast<uint64_t>(FULL_BASIS_POINTS - std::clamp(resistanceBasisPoints, 0, EFFECTIVE_CAP_BASIS_POINTS));
}

/// floor(value * numerator / 10000) for 0 <= numerator <= 10000, without
/// forming the full product.
constexpr uint64_t scaleDown(uint64_t value, uint64_t numerator)
{
	const uint64_t whole = value / FULL_BASIS_POINTS;
	const uint64_t rest = value % FULL_BASIS_POINTS;
	return whole * numerator + rest * numerator / FULL_BASIS_POINTS;
}

/// The same product rounded to the nearest unit, halves upwards.
constexpr uint64_t scaleNearest(uint64_t value, uint64_t numerator)
{
	const uint64_t whole = value / FULL_BASIS_POINTS;
	const uint64_t rest = value % FULL_BASIS_POINTS;
	return whole * numerator + (rest * numerator + FULL_BASIS_POINTS / 2) / FULL_BASIS_POINTS;
}

constexpr uint64_t absolute(int64_t value)
{
	return value < 0 ? uint64_t{0} - static_cast<uint64_t>(value) : static_cast<uint64_t>(value);
}
}

/// Sum of all contributions, in 64 bits so that no list can overflow it.
inline int64_t rawBasisPoints(const std::vector<Source> & sources)
{
	int64_t raw = 0;
	for(const auto & source : sources)
		raw += source.basisPoints;
	return raw;
}

/// clamp(raw, 0, EFFECTIVE_CAP_BASIS_POINTS).
constexpr int32_t effectiveBasisPoints(int64_t raw)
{
	return static_cast<int32_t>(std::clamp<int64_t>(raw, 0, EFFECTIVE_CAP_BASIS_POINTS));
}

/// max(0, effective - penetration). Negative penetration counts as none: there
/// is no vulnerability through this path.
constexpr int32_t usedBasisPoints(int32_t effective, int64_t penetration)
{
	const int64_t capped = std::clamp(effective, 0, EFFECTIVE_CAP_BASIS_POINTS);
	const int64_t removed = std::clamp<int64_t>(penetration, 0, EFFECTIVE_CAP_BASIS_POINTS);
	return static_cast<int32_t>(std::max<int64_t>(0, capped - removed));
}

/// The whole pipeline for one category: sum, clamp, then penetration.
inline Breakdown resolve(Kind kind, std::vector<Source> sources, int64_t penetration = 0)
{
	Breakdown result;
	result.kind = kind;
	result.rawBasisPoints = rawBasisPoints(sources);
	result.sources = std::move(sources);
	result.effectiveBasisPoints = effectiveBasisPoints(result.rawBasisPoints);
	result.penetrationBasisPoints = static_cast<int32_t>(std::clamp<int64_t>(penetration, 0, EFFECTIVE_CAP_BASIS_POINTS));
	result.usedBasisPoints = usedBasisPoints(result.effectiveBasisPoints, result.penetrationBasisPoints);
	return result;
}

/// damage * (10000 - used) / 10000 in integers, rounded down. This is the one
/// rounding rule of both seams (creature attacks and magical damage); the
/// multiplier must not be converted to floating point on the way, because
/// 100 * 0.57 is 56.99... in binary floating point. Minimum damage and damage
/// caps are applied by the caller afterwards. Non-positive damage is returned
/// unchanged. Safe for the whole int64 range.
constexpr int64_t applyToDamage(int64_t damage, int32_t usedBasisPoints)
{
	if(damage <= 0)
		return damage;
	return static_cast<int64_t>(detail::scaleDown(static_cast<uint64_t>(damage), detail::remainingBasisPoints(usedBasisPoints)));
}

inline int64_t applyToDamage(int64_t damage, const Breakdown & breakdown)
{
	return applyToDamage(damage, breakdown.usedBasisPoints);
}

/// max(1, ceil(rounds * (1 - resistance))) for an on/off hostile effect.
/// A duration that is not positive has nothing to reduce and is returned as is.
constexpr int32_t resistedDuration(int32_t rounds, int32_t magicBasisPoints)
{
	if(rounds <= 0)
		return rounds;
	const uint64_t scaled = static_cast<uint64_t>(rounds) * detail::remainingBasisPoints(magicBasisPoints);
	return static_cast<int32_t>(std::max<uint64_t>(1, (scaled + FULL_BASIS_POINTS - 1) / FULL_BASIS_POINTS));
}

/// magnitude * (1 - resistance) for a numeric hostile effect, either sign.
constexpr int64_t resistedMagnitude(int64_t magnitude, int32_t magicBasisPoints, MagnitudeRounding rounding)
{
	if(magnitude == 0)
		return 0;
	const uint64_t size = detail::absolute(magnitude);
	const uint64_t remaining = detail::remainingBasisPoints(magicBasisPoints);
	uint64_t reduced = rounding == MagnitudeRounding::TOWARD_ZERO
		? detail::scaleDown(size, remaining) : detail::scaleNearest(size, remaining);
	if(rounding == MagnitudeRounding::NEAREST_MINIMUM_ONE && reduced == 0)
		reduced = 1;
	// reduced <= size, so the negation below cannot overflow.
	return magnitude < 0 ? static_cast<int64_t>(uint64_t{0} - reduced) : static_cast<int64_t>(reduced);
}

struct EffectTerms
{
	int32_t duration = 0;
	int64_t magnitude = 0;

	bool operator==(const EffectTerms &) const = default;
};

/// Applies the single rule that belongs to the effect's kind. For
/// DAMAGE_OVER_TIME the magnitude is the damage of one tick.
constexpr EffectTerms resistedEffect(EffectKind kind, EffectTerms original, int32_t magicBasisPoints, MagnitudeRounding rounding)
{
	switch(kind)
	{
	case EffectKind::NUMERIC:
		original.magnitude = resistedMagnitude(original.magnitude, magicBasisPoints, rounding);
		break;
	case EffectKind::ON_OFF:
		original.duration = resistedDuration(original.duration, magicBasisPoints);
		break;
	case EffectKind::DAMAGE_OVER_TIME:
		original.magnitude = applyToDamage(original.magnitude, usedBasisPoints(magicBasisPoints, 0));
		break;
	case EffectKind::UNAFFECTED:
		break;
	}
	return original;
}
}

VCMI_LIB_NAMESPACE_END
