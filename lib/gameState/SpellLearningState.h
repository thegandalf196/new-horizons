/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../constants/EntityIdentifiers.h"
#include <set>
class CGameState;
struct ChangeSpells;
DLL_LINKAGE void validateSpellLearningIds(const std::set<SpellID> & spells);
/// Apply accepted durable spell knowledge and its validated resource reward together.
void applySpellLearning(CGameState & gs, ChangeSpells & pack);
