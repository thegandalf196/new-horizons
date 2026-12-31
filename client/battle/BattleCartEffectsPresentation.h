/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleHex.h"
#include "../../lib/battle/BattleHexArray.h"
#include <cstdint>

class BattleInterface;
class BattleRenderer;
class CStack;

namespace battleCartEffectsPresentation
{
/// Scene-owned readback of Hellforge burning hexes. Rebuilt strictly from live unit state on each
/// frame/load (no static caches, safe across quickload and combat restart).
class BurningHexPresentation
{
	uint32_t elapsedMs = 0;

public:
	void tick(uint32_t elapsed) { elapsedMs += elapsed; }
	void collect(BattleInterface & owner, BattleRenderer & renderer) const;
};

/// Plays a non-spell forced-displacement slide (Force Arrow push / Shadow Apothecary relocation)
/// without purple teleport fade or staging stalls.
void stackPushed(BattleInterface & owner, const CStack * stack, const BattleHexArray & destHex);

/// Queues the slide of a stack that a spell pulls (Implosion), to play along with the spell's effect.
/// Every stack pulled by one cast slides at the same time. Call before the rules move the stack.
void stackPulled(BattleInterface & owner, const CStack * stack, const BattleHexArray & destHex);
}
