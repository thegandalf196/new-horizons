/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/Destination.h"

class CGHeroInstance;
class CPlayerBattleCallback;
namespace spells { class Mechanics; }

namespace horizonsCombat
{
class RoundOutlook;

/// What the hero action comparison already knows about the cast.
struct CastPrice
{
	/// Army value of the effect of the spell itself.
	double benefit = 0;
	int mana = 0;
};

/// The champion class of the hero adds something to a cast beside the effect of the spell.
bool gainsFromCasting(const CGHeroInstance & hero);
/// Army value of that. The rules of the game say who is wounded, healed and strengthened, and by how much; how many
/// attacks and later casts profit from it is an estimate from the present positions and the Mana that is left.
/// A healing spell loses what the next round would heal anyway.
double castFollowUps(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const RoundOutlook & outlook,
	const spells::Mechanics & mechanics, const battle::Target & aim, const CastPrice & price);
}
