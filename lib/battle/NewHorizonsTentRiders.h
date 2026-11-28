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
DLL_LINKAGE int64_t tentPainReturnDamage(int64_t bodyLoss, int64_t basisPoints);
struct TentFireShieldProfile
{
	int64_t ordinaryBasisPoints = 0;
	int64_t equipmentBasisPoints = 0;
};
DLL_LINKAGE TentFireShieldProfile captureTentFireShield(const battle::Unit & bearer);
DLL_LINKAGE int64_t tentFireShieldReturnDamage(const TentFireShieldProfile & profile, int64_t bodyLoss,
	int64_t damageBeforeDefense, int64_t healthBeforeAttack, bool primary);
/// Pre-mitigation return; ordinary Fire Shield retains its pre-defense basis.
DLL_LINKAGE int64_t tentFireShieldReturnDamage(const battle::Unit & bearer, int64_t bodyLoss,
	int64_t damageBeforeDefense, int64_t healthBeforeAttack, bool primary);
}
