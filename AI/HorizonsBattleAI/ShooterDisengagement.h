/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHex.h"
#include <bitset>

VCMI_LIB_NAMESPACE_BEGIN
class CPlayerBattleCallback;
namespace battle { class Unit; }
VCMI_LIB_NAMESPACE_END

namespace horizonsCombat
{
/// What a shooter held in contact gains by stepping out of it, beyond the one shot it fires on
/// arrival. Held, it can only fight hand to hand; free, it has its whole volley at its next
/// activation, unless an enemy can stand beside it again before then. The choice loop weighs
/// this and the shot against the strike the step draws, the hand-to-hand attack and Holding.
class ShooterDisengagement
{
public:
	ShooterDisengagement(const CPlayerBattleCallback & battle, const battle::Unit & shooter);

	/// The shooter cannot shoot where it stands because an enemy is beside it.
	bool held() const { return isHeld; }
	/// The worth of the next volley from the hex, given what one shot from it is worth now.
	/// Nothing for a shooter that is not held, or at a hex an enemy can reach the side of.
	double laterVolley(BattleHex from, double shotValue);

private:
	const CPlayerBattleCallback & view;
	const battle::Unit & shooter;
	bool isHeld = false;
	bool surveyed = false;
	/// Hexes some enemy can stand beside after its own move.
	std::bitset<GameConstants::BFIELD_SIZE> contested;
};
}
