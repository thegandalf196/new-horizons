/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../constants/EntityIdentifiers.h"
#include "BattleHex.h"
#include <cstdint>
#include "CartEffectState.h"

class CBattleInfoCallback;
class CGHeroInstance;
struct BattleAttackInfo;
namespace battle { class Unit; class CUnitState; }

/// Faction Ammo Cart effects. Every effect needs a standing Cart (not supportMachineMarkers::cartDestroyed)
/// and uses the commanding hero's Cart Supply (cartScaling: Ordnance Supplies adds 20).
namespace newHorizonsCartEffects
{
struct PrimaryHit
{
	uint32_t source = 0;
	uint32_t target = 0;
	/// Hellforge: burning-hex Fire damage armed for the target's next activation end.
	int64_t hellforge = 0;
	BattleHex ignitionHex = BattleHex::INVALID;
	int64_t poison = 0;
	/// Arcane Capacitor: Magical Damage Reduction this landed Mage shot removes from the target.
	int capacitorShred = 0;
};
DLL_LINKAGE PrimaryHit primaryHit(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, int64_t appliedDamage, int64_t temporaryHealthBefore = 0);
DLL_LINKAGE int64_t hellforgeDamage(const CBattleInfoCallback & battle, const battle::Unit & target, int64_t raw);
/// Records a stronger Hellforge ignition on the struck hex. Returns whether state changed.
DLL_LINKAGE bool applyIgnition(battle::CUnitState & target, const PrimaryHit & prepared);
DLL_LINKAGE bool applyPoison(battle::CUnitState & target, const PrimaryHit & prepared, PlayerColor sourceOwner);
/// Adds the hit's Capacitor shred to the target, capped at 100 percentage points. Returns whether it changed.
DLL_LINKAGE bool applyCapacitor(battle::CUnitState & target, const PrimaryHit & prepared);

DLL_LINKAGE const CGHeroInstance * commander(const CBattleInfoCallback & battle, const battle::Unit * unit);
/// The hero's Cart profile; a Cart that does not stand on the battlefield provides no faction benefit.
DLL_LINKAGE Profile capture(const CGHeroInstance * hero, int round, bool standing);
/// Standing effects of a profile on one friendly creature stack (the Prism only reaches the four Elemental families).
DLL_LINKAGE UnitPassives passives(const Profile & profile, const battle::Unit & unit);
DLL_LINKAGE UnitPassives passives(const CBattleInfoCallback & battle, const battle::Unit * target);
/// The Supply the Cart's faction effect uses (Ordnance Supplies adds 20; Siege for captures without Quartermaster).
DLL_LINKAGE int cartScaling(const CGHeroInstance * hero);
/// The equipped Cart's faction; NONE without a Cart or for the original Cart.
DLL_LINKAGE FactionID activeFaction(const CGHeroInstance * hero);
/// The hero's equipped Cart is of this faction (outside battle: previews and texts).
DLL_LINKAGE bool equipped(const CGHeroInstance * hero, FactionID faction);
/// In battle: the hero's Cart is of this faction and its battlefield unit was not destroyed.
DLL_LINKAGE bool equipped(const CBattleInfoCallback & battle, const CGHeroInstance * hero, FactionID faction);

/// Royal Supply Wagon: 1 + floor(S/60) Speed and Initiative.
DLL_LINKAGE int wagonSpeed(int supply);
/// Muster Drum: round + floor(round x S/100) Creature Attack from round 1; nothing before it.
DLL_LINKAGE int drumAttack(int supply, int round);
/// Elemental Prism: 25% + 0.50 percentage points per Supply of vulnerability bonus damage suppressed, at most 80%.
DLL_LINKAGE int prismBasisPoints(int supply);
/// Arcane Capacitor: 5 + 0.10 x S percentage points of Magical Damage Reduction per landed Mage shot.
DLL_LINKAGE int capacitorShredBasisPoints(int supply);
/// Soul Reliquary: floor(souls x (1 + S/60)) Spell Power, at most floor(battle-start Spell Power x (0.50 + S/120)).
inline constexpr int SOULS_PER_SPELL_POWER = 20;
/// Most Spell Power that souls can give: half of the hero's own and more with Supply, rounded up.
DLL_LINKAGE int reliquaryMaximumSpellPower(int battleStartSpellPower, int supply);
DLL_LINKAGE int reliquarySpellPower(int souls, int battleStartSpellPower, int supply);
/// The hero's current Reliquary Spell Power in this battle: zero once the Reliquary is destroyed.
DLL_LINKAGE int reliquarySpellPower(const CBattleInfoCallback & battle, const CGHeroInstance & hero);
/// Battle start: the side's Cart state (the Reliquary's Spell Power snapshot).
DLL_LINKAGE State battleStart(const CGHeroInstance * hero);
/// Wood Elf or Grand Elf, whose ranged attacks gain Enchanted Quiver's Force Arrow.
DLL_LINKAGE bool quiverShooter(const battle::Unit & unit);
/// A Mage or Arch Mage, whose landed shots the Capacitor turns into shred.
DLL_LINKAGE bool capacitorShooter(const battle::Unit & unit);
/// Gog or Magog, whose ranged shots ignite the primary target's hex with Hellforge.
DLL_LINKAGE bool hellforgeShooter(const battle::Unit & unit);
/// Medusa or Medusa Queen, whose shot becomes Umbral Obelisk's ranged gaze.
DLL_LINKAGE bool obeliskShooter(const battle::Unit & unit);
/// Lizardman or Lizard Warrior, whose ranged shots apply Venom Cauldron Poison.
DLL_LINKAGE bool venomShooter(const battle::Unit & unit);
/// One of the four Elemental families or their upgrades, which the Prism protects.
DLL_LINKAGE bool prismElemental(const battle::Unit & unit);
/// Whether this unit currently replaces its ranged shot with Umbral Obelisk's ranged gaze.
DLL_LINKAGE bool obeliskRangedGaze(const CBattleInfoCallback & battle, const battle::Unit * unit);
/// Reduces the vulnerability share of damage: base is the damage without the vulnerability, amplified with it.
DLL_LINKAGE int64_t suppressVulnerability(int64_t base, int64_t amplified, int suppressionBasisPoints);

/// Enchanted Quiver Force Arrow: 50% Creature Defense ignored on Elf ranged attacks.
inline constexpr int FORCE_ARROW_DEFENSE_IGNORE_BASIS_POINTS = 5000;
/// Enchanted Quiver Force Arrow: 10% + 0.25 percentage points x S chance to push and stun after a volley (in basis points).
DLL_LINKAGE int forceArrowChanceBasisPoints(int supply);
/// Hellforge ignition: 15% + 0.15 percentage points x S of primary HP removed (in basis points).
DLL_LINKAGE int hellforgeBasisPoints(int supply);
/// Umbral Obelisk ranged gaze petrification: 20% + 0.20 percentage points x S (in basis points).
DLL_LINKAGE int obeliskGazeChanceBasisPoints(int supply);
/// Venom Cauldron Poison: 5% + 0.05 percentage points x S per tick (in basis points).
DLL_LINKAGE int venomBasisPoints(int supply);
DLL_LINKAGE int64_t fraction(int64_t amount, int basisPoints);
DLL_LINKAGE int rangedPenetration(const CBattleInfoCallback & battle, const BattleAttackInfo & attack);
}
