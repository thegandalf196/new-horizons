/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../GameConstants.h"
#include "../bonuses/Bonus.h"
#include "NewHorizonsArmorer.h"
#include "NewHorizonsOrdinaryStrike.h"

#include <functional>
#include <optional>
#include <vector>

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
class CGHeroInstance;
struct BattleAttackInfo;
struct Bonus;
struct HeroOrderState;
namespace battle
{
class Unit;
class CUnitState;
}

/// What a blow changes on the units it involves once its hits have landed. The server applies
/// it to the units it resolves the attack on, and an attack forecast to the units it walks, so
/// both carry the same state into the next blow.
namespace strikeAftermath
{
/// One blow as makeAttack sees it once its hits have landed.
struct Strike
{
	bool ranged = false;
	bool counter = false; ///< an answer to an attack (AttackDescriptor::counter)
	bool retaliation = false;
	bool counterfire = false;
	bool overwatch = false;
	bool brace = false;
	bool bulwarkPreemptive = false;
	bool cleaveFollowup = false;
	bool aerialExcursion = false;
	bool lucky = false;
	bool spellLike = false; ///< the packet's spell-like animation flag
	bool rainOfArrows = false; ///< the volley's Rain of Arrows is enabled
	std::optional<uint32_t> activeUnit; ///< the unit whose activation the attack belongs to
};

/// One unit the blow's packet struck, and the damage it dealt there.
struct Hit
{
	uint32_t victim = 0;
	int64_t damage = 0;
};

/// What attackerFields leaves for the effects the server sends once the packet is over.
struct AttackerFields
{
	std::optional<uint32_t> suppressed; ///< the unit Suppression marks (suppressionSlow)
	bool mireGrip = false; ///< Mire Grip slows the attacker (mireGripSlow)
};

/// The fields of the attacker's own state a landed blow sets: Opportunist's lucky sequence,
/// Deadeye's round, Rain of Arrows' and Suppression's activations, Mire Grip and an Aerial
/// Supremacy answer's round. `attacker` is the striking unit; `state` the state it goes on with.
DLL_LINKAGE AttackerFields attackerFields(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	battle::CUnitState & state, const Strike & strike, const std::vector<Hit> & hits);
/// The attacker starts its action, as StartAction leaves it: no longer waiting, and moved this round.
DLL_LINKAGE void startAction(battle::CUnitState & attacker);

/// What a hit sets on its victim before it is struck: Forest and Sylvan Ambush take the attack.
DLL_LINKAGE void victimBeforeHit(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, battle::CUnitState & victim);

/// One hit on a victim once it is struck (applyBattleEffects): what it dealt and what the victim had.
struct VictimHit
{
	const battle::Unit * attacker = nullptr; ///< the striker as it struck
	const battle::Unit * victim = nullptr; ///< the victim as it was before the hit
	const CGHeroInstance * victimHero = nullptr; ///< the hero fighting for the victim's side
	bool physical = false; ///< the attack's physical damage flag (BattleAttackInfo::physicalDamage)
	bool shot = false;
	bool spellLike = false;
	int64_t damage = 0; ///< what the hit took, after shields
	int64_t postShield = 0; ///< the damage after shields, before casualties
	int64_t healthBefore = 0;
};
/// What a struck victim keeps of the hit: Immovable's round, Swamp Renewal's damage, the Crossfire
/// record and Disarming Shot's retaliations. True when it changed the victim's state.
DLL_LINKAGE bool victimAfterHit(const CBattleInfoCallback & battle, const VictimHit & hit, battle::CUnitState & victim);

/// What a blow that struck its own target from the flank leaves for the Shroud of Malassa, in the
/// order the server sends it: Ambusher's spent marker on the attacker, Shadow Assault's on the
/// target, Evasive Shroud's protection on a living attacker, No Escape's slow on a living target.
struct FlankEffects
{
	bool flanking = false;
	bool ambusher = false;
	bool shadowAssault = false;
	bool evasiveShroud = false;
	bool noEscape = false;
	BattleSide side = BattleSide::NONE; ///< the attacking side, for Shadow Assault's marker
};
/// `counter`: the blow answers an attack (makeAttack's counterAttack).
DLL_LINKAGE FlankEffects flankEffects(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit & defender, int distance, bool ranged, bool counter);

/// A debuff Elemental Tides leaves after an attack, already short of what the unit carries as strongly.
struct TideDebuff
{
	enum class Kind : uint8_t { WATER_SLOW, EMBER_WAKE, RIPTIDE };
	uint32_t unit = 0;
	Kind kind = Kind::WATER_SLOW;
	int percent = 0;
	std::vector<Bonus> bonuses; ///< never empty
};
/// Water slow and Ember Wake on each unit the attack damaged, then Riptide on a living attacker
/// that melee-attacked a Water rider. `unitById` gives a living unit as the caller holds it, or null.
DLL_LINKAGE std::vector<TideDebuff> tideDebuffs(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit * defender, const std::vector<Hit> & hits, bool melee, bool counter,
	const std::function<const battle::Unit *(uint32_t)> & unitById);

/// The target's part of a blow's packet, as the primary strike's effects read it.
struct PrimaryHit
{
	bool landed = false; ///< the packet struck the target
	int64_t damage = 0; ///< what its first hit on the target dealt
	bool unmasked = false; ///< a hit on the target that is not a secondary one
	int64_t unmaskedDamage = 0;
	bool gone = false; ///< that hit killed the target, its clone, or leaves it to rebirth
	int64_t temporaryBefore = 0; ///< the target's temporary Health before the blow
};
/// The effect plans a primary strike leaves, in the order the server sends them: the specialty
/// events (Undertow, Goblin Frenzy, Vendetta and the like), the ordinary strike, Lance Formation,
/// Grave Dust, Exposed Weakness, Opening, Quick Redeployment and Crippling Bolt.
DLL_LINKAGE std::vector<newHorizonsOrdinaryStrike::EffectPlan> primaryPlans(const CBattleInfoCallback & battle,
	const BattleAttackInfo & attack, const PrimaryHit & hit);
/// What of `plan` reaches `recipient`: all of it while the unit stands, else its receipts and marks.
DLL_LINKAGE newHorizonsOrdinaryStrike::EffectPlan reachingPlan(const battle::Unit & recipient,
	const newHorizonsOrdinaryStrike::EffectPlan & plan);

/// Hardened on each living unit the packet damaged: the newer, larger mark replaces the earlier one.
/// `unitById` gives a unit as the caller holds it, or null.
DLL_LINKAGE std::vector<newHorizonsOrdinaryStrike::EffectPlan> hardenedMarks(const CBattleInfoCallback & battle,
	const std::vector<Hit> & hits, const std::function<const battle::Unit *(uint32_t)> & unitById);

/// The units No Quarter reaches before Defiant is asked: each living enemy the attack struck that
/// it leaves below the threshold. `unitById` gives a unit as the caller holds it, or null.
DLL_LINKAGE std::vector<uint32_t> noQuarterTargets(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	const std::vector<Hit> & hits, const std::function<const battle::Unit *(uint32_t)> & unitById);
/// What No Quarter puts on a unit, replacing what it put there before.
DLL_LINKAGE std::vector<Bonus> noQuarterEffects();

/// Suppression's effect on the unit it marks, while that unit lives: Speed -1 until it next acts.
DLL_LINKAGE Bonus suppressionSlow();
/// Mire Grip's effect on a living attacker it caught: Speed -2 for the battle.
DLL_LINKAGE Bonus mireGripSlow();

/// The Defend stance `unit` takes, by its own Defend or after Last Stand saved it: its effects,
/// the Defense it adds and Hold Fast's Morale floor. None for a dead unit or one Brittle keeps
/// from Defending.
DLL_LINKAGE std::optional<newHorizonsArmorer::DefendStance> defendStance(const CBattleInfoCallback & battle,
	const battle::Unit & unit, bool holding = true);

/// Whether the defender's Toxic Spines (Bulwark) still answer a reflection this round.
DLL_LINKAGE bool toxicSpinesReady(const CBattleInfoCallback & battle, const battle::CUnitState & defender, bool ranged);
/// Toxic Spines on a reflection that took `reflectedLoss` health from the attacker: the defender
/// spends them for the round and the attacker takes their physical poison. Returns whether the
/// poison took hold.
DLL_LINKAGE bool applyToxicSpines(const CBattleInfoCallback & battle, battle::CUnitState & attacker,
	battle::CUnitState & defender, int64_t reflectedLoss);

/// Whether a primary melee blow spends the attacker's Charge Order (travel >= 3, eligible unit).
DLL_LINKAGE bool chargeConsumedByBlow(const battle::Unit & attacker, int travel, bool ranged, bool counter);
/// Records the attacker as having spent Charge in `orders` when `chargeConsumedByBlow` holds.
/// Returns whether `orders` changed.
DLL_LINKAGE bool consumeCharge(const battle::Unit & attacker, int travel, bool ranged, bool counter,
	std::vector<HeroOrderState> & orders);
}

VCMI_LIB_NAMESPACE_END
