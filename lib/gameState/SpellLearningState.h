/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CGameState;
struct ChangeSpells;
/// Apply accepted durable spell knowledge and its validated resource reward together.
void applySpellLearning(CGameState & gs, ChangeSpells & pack);
