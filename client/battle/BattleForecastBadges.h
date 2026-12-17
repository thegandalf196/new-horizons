/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/// The small casualty badges of the battlefield. While a stack aims an attack
/// the cursor carries the creatures that will perish and, below it, the
/// attacker's own losses to the retaliation; while a damaging spell is aimed
/// each stack it would hurt carries its losses. The numbers are the ones the
/// status bar prints from the same forecast: this model only decides which
/// badges exist and what they read.
namespace battleForecastBadges
{
struct Kills
{
	int64_t min = 0;
	int64_t max = 0;
};

/// "3" when both ends agree, "0-1" when they differ.
inline std::string text(Kills kills)
{
	const auto low = std::max<int64_t>(0, std::min(kills.min, kills.max));
	const auto high = std::max<int64_t>(0, std::max(kills.min, kills.max));
	return low == high ? std::to_string(low) : std::to_string(low) + "-" + std::to_string(high);
}

struct AttackBadges
{
	/// Target creatures that will perish; present for every attack.
	std::optional<std::string> kills;
	/// The attacker's creatures lost to the retaliation; absent when none comes.
	std::optional<std::string> losses;
};

/// A melee attack: the retaliation badge exists only when a retaliation deals damage.
inline AttackBadges melee(Kills kills, bool retaliationDealsDamage, Kills losses)
{
	AttackBadges result;
	result.kills = text(kills);
	if(retaliationDealsDamage)
		result.losses = text(losses);
	return result;
}

/// A shot is never answered by a retaliation here: only the kills badge.
inline AttackBadges shot(Kills kills)
{
	AttackBadges result;
	result.kills = text(kills);
	return result;
}

/// One stack's share of a spell's forecast: a badge only when the spell hurts it.
inline std::optional<std::string> spellHit(int64_t healthDelta, int64_t unitsDelta)
{
	if(healthDelta >= 0)
		return std::nullopt;
	const auto killed = std::max<int64_t>(0, -unitsDelta);
	return text({killed, killed});
}

/// The badges of the hovered action. They belong to one hex and one acting
/// stack, so they vanish as soon as either changes.
struct State
{
	int32_t hex = -1;
	uint32_t actor = UINT32_MAX;
	AttackBadges attack;
	/// The attacked stack, whose count box the cursor badges keep clear of.
	uint32_t attackTarget = UINT32_MAX;
	std::vector<std::pair<uint32_t, std::string>> stacks;

	bool empty() const { return !attack.kills && !attack.losses && stacks.empty(); }
	bool current(int32_t hoveredHex, uint32_t activeUnit) const
	{
		return !empty() && hex == hoveredHex && actor == activeUnit;
	}
};
}
