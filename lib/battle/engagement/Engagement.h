/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../BattleAttackInfo.h"
#include "../IBattleInfoCallback.h"

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;

/// One attack action described as the ordered blows the server resolves, so that the
/// server, the forecast and the AI agree on which blows happen and how each is struck.
/// Nothing here is saved or sent; it is rebuilt whenever it is needed.
namespace battle::engagement
{
enum class BlowRole : uint8_t
{
	PRIMARY,
	RETALIATION, ///< the defender's ordinary answer after the attacker's first blow
	FIRST_STRIKE, ///< the defender's answer before the attacker's first blow
	PREEMPTIVE, ///< Brace: travels the counter path but is not a retaliation
	RANGED_RETALIATION, ///< a shot answering the first shot of a volley, or before it with First Strike
	COUNTERFIRE ///< Archery's half-damage shot answering the first shot that hurts, once a round
};

/// When the walker skips a blow, judged on the units as they are at that moment.
enum class BlowGate : uint8_t
{
	ACTOR_AND_VICTIM_ALIVE,
	ALSO_RETALIATION_LEFT,
	COUNTERFIRE_UNSPENT ///< also: the blow before it hurt this actor, and no Counterfire yet this round
};

struct Blow
{
	uint32_t actor = 0;
	uint32_t victim = 0;
	BlowRole role = BlowRole::PRIMARY;
	BlowGate gate = BlowGate::ACTOR_AND_VICTIM_ALIVE;
	bool ranged = false;
	bool secondary = false; ///< a further unit struck by the same blow
	int index = 0; ///< zero-based among the actor's blows of this action
	BattleHex actorPos = BattleHex::INVALID; ///< invalid: where the actor stands
	BattleHex victimPos = BattleHex::INVALID;
	/// Hexes the mover travelled voluntarily: before this blow when the actor moved,
	/// before the provoking blow for a retaliation.
	int travel = 0;
	int voluntaryFlight = 0;

	bool operator==(const Blow &) const = default;
};

/// The move before a melee attack; a shot has none.
struct Leg
{
	BattleHex from = BattleHex::INVALID;
	int distance = 0;
	int voluntaryFlight = 0;
};

struct Engagement
{
	uint32_t attacker = 0;
	uint32_t defender = 0;
	Leg leg;
	std::vector<Blow> blows;
	/// Not empty: this attack is not described yet, and consumers keep their own path.
	std::string unsupported;

	bool supported() const { return unsupported.empty(); }
};

/// Which end of each blow's range a walk takes, seen from the action's attacker;
/// the defender's blows take the opposite end.
enum class Roll : uint8_t { LOW, MID, HIGH };

struct BlowOutcome
{
	Blow blow;
	DamageEstimation range;
	int64_t damage = 0;
	int64_t kills = 0;
};

struct Outcome
{
	int64_t dealt = 0; ///< damage and kills of the attacker's blows on the defender
	int64_t killed = 0;
	int64_t taken = 0; ///< damage and kills of the defender's blows on the attacker
	int64_t lost = 0;
	std::vector<BlowOutcome> blows; ///< the blows whose gate held, in order
};

struct Forecast
{
	DamageEstimation dealt;
	DamageEstimation taken;
};

/// Melee blows or shots of one action: the unit's attacks and those its fighting hero grants.
/// A ranged blow is also gated on the shots the actor still has.
DLL_LINKAGE int blowCount(const CBattleInfoCallback & battle, const Unit & attacker, BattleSide side, bool ranged);
/// The shots a volley fires at most: its blows, limited by the shots the shooter has left.
DLL_LINKAGE int volleyShots(const CBattleInfoCallback & battle, const Unit & shooter);
/// An ordinary melee attack from `leg.from` on `defender`.
DLL_LINKAGE Engagement meleeEngagement(const CBattleInfoCallback & battle, const Unit & attacker,
	const Unit & defender, const Leg & leg);
/// An ordinary volley of `shooter` at `target`.
DLL_LINKAGE Engagement rangedEngagement(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target);
/// The only conversion from a blow to the facts its damage is calculated from.
DLL_LINKAGE BattleAttackInfo blowInfo(const Blow & blow, const Unit & actor, const Unit & victim);
/// Plays the blows on copies of the engagement's two units; the battle is not changed.
DLL_LINKAGE Outcome walk(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender, Roll roll);
/// The envelope of the low and the high walk.
DLL_LINKAGE Forecast forecast(const CBattleInfoCallback & battle, const Engagement & engagement,
	const Unit & attacker, const Unit & defender);
/// A melee forecast for `firstBlow` (attacker, defender, attackerPos, charge and flight):
/// the engagement's envelope when it is described, otherwise the one-blow estimate.
DLL_LINKAGE DamageEstimation estimateMelee(const CBattleInfoCallback & battle, const BattleAttackInfo & firstBlow,
	DamageEstimation * retaliation);
/// A volley forecast: the engagement's envelope when it is described, otherwise one shot's
/// estimate repeated for every shot the shooter has, up to what the target has left.
DLL_LINKAGE DamageEstimation estimateVolley(const CBattleInfoCallback & battle, const Unit & shooter,
	const Unit & target, DamageEstimation * retaliation);
}

VCMI_LIB_NAMESPACE_END
