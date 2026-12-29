/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../constants/EntityIdentifiers.h"

/// Random draws that a hero's levels decide.
///
/// Every match has one hero seed, fixed when it begins and kept in its saves
/// (GameRandomizer). A draw follows from that seed, its kind, the hero and the level, and
/// from nothing else: loading a save and doing other things first cannot change it.
namespace heroLevelDraws
{
/// What a draw decides. Each kind has its own numbers, so that adding a draw to one leaves the
/// others as they were. The values are part of saved matches: add new ones, never renumber.
enum class Kind : uint8_t
{
	/// Not one level but the hero's own stream: levels gained without a choice, and the
	/// attributes of the original rules.
	STREAM = 0,
	/// Skills and perks offered for the level.
	SKILL_OFFER = 1,
	/// Attribute points gained with the level. No rule draws them yet.
	ATTRIBUTES = 2
};

/// Seed of a generator for one draw. The numbers are the same on every platform.
DLL_LINKAGE int32_t seed(int32_t heroSeed, Kind kind, HeroTypeID hero, int32_t level);
}
