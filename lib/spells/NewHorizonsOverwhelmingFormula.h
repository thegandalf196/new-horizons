/*
 * NewHorizonsOverwhelmingFormula.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include "../networkPacks/PacksForClientBattle.h"

#include <optional>

class CBattleInfoCallback;
class CSpell;

namespace spells
{
/// Build, but do not apply, the side's first qualifying actual-damage claim.
/// Only a direct hero cast claims: call it with that cast's token, before
/// publishing its injuries.
DLL_LINKAGE std::optional<SetOverwhelmingFormulaState> overwhelmingFormulaClaim(
	const CBattleInfoCallback & battle, const CSpell * spell,
	BattleSide casterSide, uint64_t castToken, const std::vector<BattleStackAttacked> & hits);
}
