/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceMath.h"

#include <array>
#include <string_view>

VCMI_LIB_NAMESPACE_BEGIN

/// How Magic Resistance shrinks a hostile timed effect when it is applied.
/// Header-only on purpose, like ResistanceMath.h: the walker over a cast's
/// effect packet (spells::resistAppliedEffects), the spell previews and the
/// tests share this arithmetic and these names bit for bit.
namespace resistance
{
/// The Magic Resistance a hostile effect meets. The caster's effect
/// penetration (Precise Casting) is taken from the target's shown value; an
/// Insistent floor keeps at least floorPercent of the effect, which is the
/// same as meeting at most 100 - floorPercent points. Of the two the better
/// one for the caster applies: they do not add.
constexpr int32_t effectBasisPoints(int32_t shownBasisPoints, int32_t penetrationBasisPoints, int32_t floorPercent)
{
	int32_t used = std::max(0, std::clamp(shownBasisPoints, 0, EFFECTIVE_CAP_BASIS_POINTS) - std::max(0, penetrationBasisPoints));
	if(floorPercent > 0)
		used = std::min(used, (100 - std::min(floorPercent, 100)) * 100);
	return used;
}

/// The Insistent floor is a floor: after rounding, the kept magnitude is never
/// below floorPercent of the original; at that edge it rounds toward the caster.
constexpr int64_t flooredMagnitude(int64_t original, int64_t kept, int32_t floorPercent)
{
	if(floorPercent <= 0)
		return kept;
	const int64_t size = original < 0 ? -original : original;
	const int64_t minimum = (size * std::min(floorPercent, 100) + 99) / 100;
	if((kept < 0 ? -kept : kept) >= minimum)
		return kept;
	return original < 0 ? -minimum : minimum;
}

/// Rows whose magnitude the producer resolves itself before the effect is
/// built, so the walker leaves the built bonus as it is: Frailty accumulates a
/// stored total, and only each cast's addition meets Magic Resistance.
inline constexpr std::array PRODUCER_RESOLVED_ROWS{std::string_view("new-horizons:frailty")};

constexpr bool producerResolvesRow(std::string_view key)
{
	for(const auto row : PRODUCER_RESOLVED_ROWS)
		if(row == key)
			return true;
	return false;
}

/// A `status:<name>` row of the effect table and the runtime identity of the
/// bonus it classes: the bonus's statusIdentity or, for a marker without one,
/// its stacking key. Capture refuses a `status:` row that is not listed here.
struct StatusBinding
{
	std::string_view name;
	std::string_view identity;
};

/// An identity that starts with `state:` names an effect held in unit or
/// battle state, or computed where it is read, not a bonus: it binds the row
/// for the code that reads it and never matches a bonus. A name may have
/// several identities (one per side or per variant).
constexpr std::array STATUS_BINDINGS{
	StatusBinding{"frostMantleChill", "new-horizons:frostMantle.chill"},
	StatusBinding{"livingInferno", "state:livingInferno.fireWalls"},
	StatusBinding{"hellforgeIgnition", "state:cartIgnition"},
	StatusBinding{"ordinaryCreatureBurn", "ordinaryCreatureBurn"},
	StatusBinding{"frozen", "frozen"},
	StatusBinding{"cripple", "cripple"},
	StatusBinding{"cripplingBolt", "new-horizons:gerwulf:cripple"},
	StatusBinding{"stun", "new-horizons:yog:concussiveStun"},
	StatusBinding{"graveDust", "graveDust"},
	StatusBinding{"fortunateAim", "state:sylvanTactics.disrupted"},
	StatusBinding{"earthsingerHold", "new-horizons:earthsinger:quicksand-hold"},
	StatusBinding{"ironAndShadowMark", "new-horizons:dungeon-specialty:iron-and-shadow"},
	StatusBinding{"coordinatedMarks", "consecratedTarget"},
	StatusBinding{"coordinatedMarks", "featheredFeint"},
	StatusBinding{"coordinatedMarks", "featheredFeintDenial"},
	StatusBinding{"waterTideSlow", "new-horizons:elementalTides:slow"},
	StatusBinding{"spellshock", "new-horizons:warcasting.spellshock"},
	StatusBinding{"exposedWeakness", "new-horizons:shroudOfMalassa.exposedWeakness.attacker.v1"},
	StatusBinding{"exposedWeakness", "new-horizons:shroudOfMalassa.exposedWeakness.defender.v1"},
	StatusBinding{"warcastOpening", "new-horizons:warcast.opening.exposed.attacker"},
	StatusBinding{"warcastOpening", "new-horizons:warcast.opening.exposed.defender"},
	StatusBinding{"shadowHex", "state:shroudOfMalassa.shadowHex"},
	StatusBinding{"brittle", "new-horizons:rampart-specialty:brittle"},
};

constexpr std::string_view STATUS_ROW_PREFIX = "status:";

/// True when the table name has a binding.
constexpr bool statusNameBound(std::string_view name)
{
	return std::ranges::any_of(STATUS_BINDINGS, [name](const StatusBinding & binding) { return binding.name == name; });
}

/// The bound name of a runtime identity: a bonus's statusIdentity or stacking
/// key. Empty for an identity no row classes.
constexpr std::string_view statusNameOf(std::string_view identity)
{
	if(identity.empty() || identity.starts_with("state:"))
		return {};
	for(const auto & binding : STATUS_BINDINGS)
		if(binding.identity == identity)
			return binding.name;
	return {};
}
}

VCMI_LIB_NAMESPACE_END
