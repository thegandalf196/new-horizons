/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

#include <functional>

VCMI_LIB_NAMESPACE_BEGIN

class CStack;

namespace battle::engagement
{
/// The further units one blow strikes beside its victim: the server's secondary targets.
struct AreaVictims
{
	Units units;
	bool customAnimation = false;
	SpellID spellLike = SpellID::NONE; ///< the spell whose area a spell-like shot also strikes
};

/// The units a blow of `actor` aimed at `aim` strikes beside `victim`: a breath, a multi-hex or
/// area attack and the area of a spell-like shot. `actorPos`: where the actor strikes from, when
/// it is not where it stands; `attacked` replaces the hexes' own victims (an aerial excursion).
DLL_LINKAGE AreaVictims areaVictims(const CBattleInfoCallback & battle, const CStack & actor, const Unit * victim,
	BattleHex aim, bool ranged, BattleHex actorPos = BattleHex::INVALID,
	const std::function<std::pair<Units, bool>()> & attacked = nullptr);

namespace shares
{
/// The shares of the described blows, in the order the server deals them.
std::vector<Share> describe(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender);
/// Rain of Arrows' victim: the enemy of `shooter` beside the target's hexes with the most health
/// (resolveRainOfArrows). `current` gives a unit as the walk has it now.
const Unit * rainVictim(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target,
	const std::function<const Unit &(const Unit &)> & current);
/// The part of `dealt` that Rain of Arrows deals to `victim`, and whether it is magical.
std::pair<int64_t, bool> rainDamage(const Unit & shooter, const Unit & victim, const Share & share, int64_t dealt);
}
}

VCMI_LIB_NAMESPACE_END
