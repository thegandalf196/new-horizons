/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/Destination.h"

class CGHeroInstance;
class CPlayerBattleCallback;
namespace spells { class Mechanics; }

namespace horizonsCombat
{
class RoundOutlook;

/// The champion class of the hero adds something to a cast beside the effect of the spell.
bool gainsFromCasting(const CGHeroInstance & hero);
/// Army value of that: stronger attacks still to come in this round, and Health for the undead.
double castFollowUps(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const RoundOutlook & outlook,
	const spells::Mechanics & mechanics, const battle::Target & aim);
}
