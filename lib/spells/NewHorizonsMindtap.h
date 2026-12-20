/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../battle/BattleSide.h"
#include "../constants/EntityIdentifiers.h"
class ServerCallback;
class CBattleInfoCallback;
namespace newHorizonsMindtap
{
/// Recover capacity-limited Normal Mana from a genuine opposing hero cast.
/// paidMana is the accepted modified spell cost; caster refunds remain separate.
DLL_LINKAGE void apply(ServerCallback &, const CBattleInfoCallback &,
	BattleSide originalCasterSide, SpellID, int paidMana);
}
