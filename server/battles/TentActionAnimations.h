/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHex.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include <vector>

class CGameHandler;

namespace tentActions
{
/// Reuse a stock spell's affect animation and cast sound for a Tent action.
void playSpellAffect(CGameHandler & handler, BattleID battleID, SpellID spellId,
	const std::vector<BattleAnimationPlayed::Target> & targets, bool secondary = false, bool withSound = true);

/// Reuse a stock spell's hit/impact animation and cast sound on a target hex (e.g. Lich Death Cloud).
void playSpellHitHex(CGameHandler & handler, BattleID battleID, SpellID spellId, const BattleHex & hex);

/// Play only a stock spell's cast sound (e.g. Teleport before a teleporting BattleStackMoved).
void playSpellSound(CGameHandler & handler, BattleID battleID, SpellID spellId);
}
