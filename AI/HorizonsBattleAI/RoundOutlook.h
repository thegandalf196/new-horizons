/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleHex.h"

#include <cstdint>
#include <vector>

class CPlayerBattleCallback;
class CStack;
class CGHeroInstance;
namespace battle { class Unit; }

namespace horizonsCombat
{
/// What one stack is expected to do and to suffer while the present positions last.
/// All values are army value, the unit every hero action is compared in.
struct StackOutlook
{
	const battle::Unit * unit = nullptr;
	bool mine = false;
	bool shoots = false;
	/// The hostile stack its next attack most likely goes to.
	const battle::Unit * prey = nullptr;
	/// Hexes between the two.
	int distance = 0;
	/// Rounds of walking before its first attack; 0 when it can attack in its next activation.
	int approach = 0;
	/// Expected harm of one activation spent attacking, and the hit points behind it.
	double output = 0;
	double outputHitPoints = 0;
	/// Expected loss per round to hostile creatures, all of it and the part that is shot.
	double incoming = 0;
	double incomingShot = 0;
	double incomingHitPoints = 0;
};

/// One reading of the battle shared by every Order and lasting spell the hero considers.
/// It costs one damage estimate per stack, so it is built once per hero prompt.
class RoundOutlook
{
public:
	RoundOutlook(const CPlayerBattleCallback & battle, const CStack & actor);

	const std::vector<StackOutlook> & stacks() const { return outlooks; }
	const StackOutlook * of(const battle::Unit * unit) const;
	/// The attacks the stack still makes within that many rounds, this one included.
	/// Later rounds count less the sooner the battle is likely to end.
	double attacks(const StackOutlook & stack, int rounds) const;
	/// The rounds of enemy attention still to come within that many rounds.
	double roundsUnderAttack(const StackOutlook & stack, int rounds) const;
	/// Army value of one hit point of the average living stack of a side.
	double hitPointValue(bool mine) const { return mine ? ownHitPointValue : enemyHitPointValue; }
	/// The chance that the battle still goes on a round from now.
	double persistence() const { return stay; }

private:
	std::vector<StackOutlook> outlooks;
	double stay = 0.5;
	double ownHitPointValue = 0;
	double enemyHitPointValue = 0;
};
}
