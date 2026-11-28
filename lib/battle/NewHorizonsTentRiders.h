/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "TentRiderState.h"
#include "../constants/EntityIdentifiers.h"

class CBattleInfoCallback;
struct BattleAttackInfo;
struct Bonus;
namespace battle { class Unit; class CUnitState; }
namespace newHorizonsEquipment
{
DLL_LINKAGE bool isTentRiderBonus(const Bonus * bonus);
DLL_LINKAGE const battle::TentRiderState & tentRiders(const battle::Unit & unit);
DLL_LINKAGE battle::TentRiderState tentRiderGrant(FactionID faction, int siege);
DLL_LINKAGE bool tentRiderUseful(const CBattleInfoCallback & battle,
	const battle::Unit * healer, const battle::Unit * patient);
DLL_LINKAGE bool grantTentRider(battle::TentRiderState & current, const battle::TentRiderState & grant);
/// Exact chosen direct physical primary strike. Retaliation and extras keep preparation.
DLL_LINKAGE int tentAttackPenetrationBasisPoints(const CBattleInfoCallback & battle, const BattleAttackInfo & attack);
DLL_LINKAGE int tentAttackDamageBasisPoints(const CBattleInfoCallback & battle, const BattleAttackInfo & attack);
}
