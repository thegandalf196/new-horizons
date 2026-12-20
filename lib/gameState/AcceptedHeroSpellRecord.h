/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class BattleInfo;
struct BattleSpellCast;

/// Battle-side records of an accepted hero cast, after its allowance commit: cast count,
/// Temporal Field, Extend Spell, Hero Action use, Mana spent, Cross-School Formula,
/// Warcasting history, the completed-cast markers and the opposing Staffbreaker stack.
/// Creature casts and rejected requests never reach it.
DLL_LINKAGE void recordAcceptedHeroSpell(BattleInfo & battle, const BattleSpellCast & pack, bool spendsHeroAllowance);
