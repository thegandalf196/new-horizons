/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>

class BattleInfo;
struct Bonus;
class IBattleInfo;
struct BattleAttackInfo;
struct DamageEstimation;
class CGHeroInstance;
class CBattleInfoCallback;
enum class BattleSide : int8_t;
namespace battle
{
class CUnitState;
class Unit;
struct DamageContext;
}

/// Hit markers of the Ammo Cart and the First Aid Tent. Reinforced machines
/// lose two markers per melee strike, one per ranged strike or damaging spell,
/// and two to Counter-Battery. Periodic damage removes none. Historical captures
/// keep one marker per ordinary strike. CUnitState::damageInternal applies the
/// rule, so real damage, previews and AI forecasts share it.
namespace supportMachineMarkers
{
constexpr int BASE_MARKERS = 4;
constexpr int LEGACY_BASE_MARKERS = 2;
constexpr int REINFORCED_MARKER_MULTIPLIER = 2;
constexpr int MELEE_MARKERS = 2;
constexpr int SUPPLY_PER_MARKER = 20;
constexpr int COUNTER_BATTERY_MARKERS = 2;
constexpr auto CAPACITY_STACKING = "new-horizons:quartermaster:hit-markers";

/// The Ammo Cart and the First Aid Tent; Ballista and Catapult keep hit points.
DLL_LINKAGE bool isMarkerMachine(const battle::Unit & unit);
/// Maximum markers of the hero's Cart (cart) or Tent at battle start:
/// Reinforced machines double the historical 2 + floor(Supply / 20), including
/// the +1 Cart Well-Stocked or Tent Reinforced Pavilion perk.
DLL_LINKAGE int startingMarkers(const CGHeroInstance * hero, bool cart);
/// The battle-long Health bonus that moves a Cart or Tent from its creature Health to its marker capacity.
DLL_LINKAGE std::shared_ptr<Bonus> capacityBonus(int extra);
/// Hit points one damage application removes from a marker machine: none for damage over
/// time, otherwise the context's marker count (1 or 2) for each landed strike.
DLL_LINKAGE int64_t markerLoss(int64_t amount, const battle::DamageContext * context, bool alreadyMarkedThisAction);
/// Battle AI worth of removing markers from a Cart or Tent (provisional: a tenth of its
/// AI value, half for the markers removed in proportion and half for destroying it).
DLL_LINKAGE float aiTargetValue(const battle::Unit & machine, uint64_t markersRemoved);
/// Destroys a unit outright (the victory cheat): a Cart or Tent loses one hit marker per hit,
/// so it is hit until it falls. Returns the health removed.
DLL_LINKAGE int64_t destroy(battle::CUnitState & state);
/// Battle start: Quartermaster Spare Parts readies each Cart and Tent of its hero.
DLL_LINKAGE void armSpareParts(BattleInfo & battle);
/// The damage seam: reduces an amount dealt to a marker machine to its marker loss, and lets
/// a ready Spare Parts absorb the entire first hit the machine would take (spending it).
DLL_LINKAGE void absorbHit(int64_t & amount, bool & sparePartReady, const battle::DamageContext * context, bool alreadyMarkedThisAction);
/// Markers a single strike removes: Counter-Battery 2, reinforced melee 2,
/// ranged and historical ordinary strikes 1, independent of damage type.
DLL_LINKAGE int attackMarkers(const CBattleInfoCallback & battle, const battle::Unit * attacker,
	const battle::Unit & defender, bool shooting);
/// A creature or machine attack on a marker machine deals its markers, never hit points.
DLL_LINKAGE void normalizeAttack(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, DamageEstimation & estimate);
/// The side's deployed Ammo Cart unit, dead or alive; nullptr when the battle has none.
DLL_LINKAGE const battle::Unit * cartUnit(const CBattleInfoCallback & battle, BattleSide side);
/// The side's Ammo Cart stands on the battlefield. Battles without a Cart unit report false.
DLL_LINKAGE bool cartStanding(const CBattleInfoCallback & battle, BattleSide side);
DLL_LINKAGE bool cartStanding(const IBattleInfo & battle, BattleSide side);
/// The side's deployed Ammo Cart was destroyed. The faction effects of an equipped Cart apply
/// unless it was: a battle without a Cart unit (an older replay or a test that equips the Cart
/// after deployment) keeps the equipment's effects.
DLL_LINKAGE bool cartDestroyed(const CBattleInfoCallback & battle, BattleSide side);
DLL_LINKAGE bool cartDestroyed(const IBattleInfo & battle, BattleSide side);
}

namespace supportMachineMarkers
{
/// Transient record of the machines that lost a marker in the current action,
/// with the unit acting when they did. Packet application keeps the server and
/// client copies equal; it is never serialized because a battle never is,
/// and every action starts with it cleared.
class DLL_LINKAGE MarkerLedger
{
	std::map<uint32_t, uint32_t> marked; // machine -> actor
public:
	void record(uint32_t machine, uint32_t actor);
	bool contains(uint32_t machine) const { return marked.count(machine) != 0; }
	/// A new action: clears every mark, except those of a follow-up shot's own first shot.
	void startAction(uint32_t actor, bool followUpShot);
	/// The action ended: keeps only the marks of an actor whose follow-up shot is pending.
	void endAction(const std::function<bool(uint32_t)> & followUpPending);
	void clear() { marked.clear(); }
};

/// StartAction application: the acting unit's pending Master Gunner follow-up keeps its first shot's marks.
DLL_LINKAGE void startAction(BattleInfo & battle, int32_t actor);
/// EndAction application.
DLL_LINKAGE void endAction(BattleInfo & battle);
}
