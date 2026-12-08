/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../constants/EntityIdentifiers.h"
#include <cstdint>
#include "CartEffectState.h"

class CBattleInfoCallback;
class CGHeroInstance;
struct BattleAttackInfo;
namespace battle { class Unit; class CUnitState; }

namespace newHorizonsCartEffects
{
struct PrimaryHit
{
	uint32_t source = 0;
	uint32_t target = 0;
	int64_t hellforge = 0;
	int64_t poison = 0;
};
DLL_LINKAGE PrimaryHit primaryHit(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, int64_t actualBodyHP);
DLL_LINKAGE int64_t hellforgeDamage(const CBattleInfoCallback & battle, const battle::Unit & target, int64_t raw);
DLL_LINKAGE bool applyPoison(battle::CUnitState & target, const PrimaryHit & prepared, PlayerColor sourceOwner);

DLL_LINKAGE const CGHeroInstance * commander(const CBattleInfoCallback & battle, const battle::Unit * unit);
/// The hero's Cart profile; a Cart that does not stand on the battlefield provides no faction benefit.
DLL_LINKAGE Profile capture(const CGHeroInstance * hero, int round, bool standing);
DLL_LINKAGE UnitPassives passives(const Profile & profile);
DLL_LINKAGE UnitPassives passives(const CBattleInfoCallback & battle, const battle::Unit * target);
DLL_LINKAGE int shotLuck(const CBattleInfoCallback & battle, const battle::Unit * source, bool shooting);
/// The Supply the Cart's faction effect uses (Ordnance Supplies adds 20; Siege for captures without Quartermaster).
DLL_LINKAGE int cartScaling(const CGHeroInstance * hero);
/// The equipped Cart's faction; NONE without a Cart or for the original Cart.
/// Every faction benefit, forecast and preview reads this gate.
DLL_LINKAGE FactionID activeFaction(const CGHeroInstance * hero);
DLL_LINKAGE bool quiverAvailable(const State & state, int round);
DLL_LINKAGE void consumeQuiver(State & state, int round);
/// The hero's equipped Cart is of this faction (outside battle: previews and texts).
DLL_LINKAGE bool equipped(const CGHeroInstance * hero, FactionID faction);
/// In battle: the hero's Cart is of this faction and its battlefield unit was not destroyed.
DLL_LINKAGE bool equipped(const CBattleInfoCallback & battle, const CGHeroInstance * hero, FactionID faction);
DLL_LINKAGE int wagonBasisPoints(int siege);
DLL_LINKAGE int quiverLuck(int siege);
DLL_LINKAGE int capacitorLimit(int siege);
DLL_LINKAGE int hellforgeBasisPoints(int siege);
DLL_LINKAGE int reliquaryBasisPoints(int siege);
DLL_LINKAGE int obeliskBasisPoints(int siege);
DLL_LINKAGE int drumInitiative(int siege);
DLL_LINKAGE int venomBasisPoints(int siege);
DLL_LINKAGE int prismBasisPoints(int siege);
DLL_LINKAGE int64_t fraction(int64_t amount, int basisPoints);
DLL_LINKAGE int rangedPenetration(const CBattleInfoCallback & battle, const BattleAttackInfo & attack);
DLL_LINKAGE int magicalProtection(const CBattleInfoCallback & battle, const battle::Unit * target);
}
