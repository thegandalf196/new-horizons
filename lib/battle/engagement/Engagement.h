/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../BattleAttackInfo.h"
#include "../IBattleInfoCallback.h"

#include <functional>

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
namespace battle
{
class CUnitState;
}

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
	PREEMPTIVE, ///< a strike before the blow after it, made only when that blow is (see `Preempt`)
	RANGED_RETALIATION, ///< a shot answering the first shot of a volley, or before it with First Strike
	COUNTERFIRE, ///< Archery's half-damage shot answering the first shot that hurts, once a round
	OVERWATCH ///< a waiting shooter's reaction shot at the mover, where its move pauses (`pathStep`)
};

/// When the walker skips a blow, judged on the units as they are at that moment.
enum class BlowGate : uint8_t
{
	ACTOR_AND_VICTIM_ALIVE,
	ALSO_RETALIATION_LEFT,
	COUNTERFIRE_UNSPENT ///< also: the blow before it hurt this actor, and no Counterfire yet this round
};

/// Which reaction a PREEMPTIVE blow is. Each answers the blow after it from inside makeAttack.
enum class Preempt : uint8_t
{
	NONE,
	BRACE, ///< the Stand Ready Order: not a retaliation, at the Order's damage
	BATTLECRAFT ///< Battlecraft's Pre-emptive Strike: once a round for a Defending stack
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
	/// Made only once the engagement has killed this many of the defender's creatures (Ferocity).
	int kills = 0;
	bool ferocity = false; ///< one of Ferocity's extra blows
	/// Part of a Relentless Barrage: made only after the shooter's shots killed, while it can
	/// still move and shoot; the first repeat it cannot make ends the barrage.
	bool barrage = false;
	int damagePercent = 100; ///< the shot's own multiplier, such as Relentless Barrage's
	Preempt preempt = Preempt::NONE;
	int preemptivePercent = 0; ///< a Battlecraft pre-emptive strike's damage percent
	/// An answer the attacker's retaliation block would deny: made only while the answering
	/// side's Armorer Defiant is unused, which it then spends.
	bool defiant = false;
	/// An answer the attacker's Fearless Advance may prevent: one chance roll.
	bool fearless = false;
	int enchantedPercent = 0; ///< what an enchanted attack adds to it (`enchant`)
	int cleavePercent = 0; ///< Cleave's blow on an enemy beside one the blow before destroyed
	int pathStep = -1; ///< OVERWATCH: the pause of `Leg::path` at which the shot strikes the mover

	bool operator==(const Blow &) const = default;
};

/// An obstacle that acts on the mover where its move pauses.
struct Hazard
{
	int32_t obstacle = 0; ///< the obstacle's unique id
	int step = 0; ///< the pause of `Leg::path` at which it acts
	bool stops = false; ///< the move ends there, and the attack with it

	bool operator==(const Hazard &) const = default;
};

/// How a unit traverses hexes: voluntary movement (plain move or attack approach) vs forced
/// hex-by-hex displacement (push/pull). Teleports and blinks vanish and reappear without a hex leg.
enum class MoveKind : uint8_t
{
	VOLUNTARY,
	ATTACK_APPROACH,
	FORCED
};

enum class GateAction : uint8_t
{
	NONE,
	OPEN,
	CLOSE
};

/// One described segment of a unit's movement path: the tiles committed in one step,
/// any gate change, whether obstacles act here, and any crossed transit-hazard hexes.
struct PathSegment
{
	BattleHexArray tiles;
	BattleHexArray passedTiles; ///< hexes cleared without hitting an obstacle in this segment
	GateAction gateAction = GateAction::NONE;
	bool gateBeforeTransit = false;
	bool deferredGateClose = false;
	bool checkObstacles = false;
	BattleHexArray transitHazards;
	std::vector<uint32_t> overwatchReactors;
};

/// Complete described path of a unit's movement (plain move, attack approach, or forced displacement).
struct MovementPlan
{
	MoveKind kind = MoveKind::VOLUNTARY;
	BattleHex start = BattleHex::INVALID;
	BattleHex destination = BattleHex::INVALID;
	int distance = 0;
	bool flying = false;
	std::vector<PathSegment> segments;
	std::vector<BattleHex> path;
	std::vector<Hazard> hazards;
	std::vector<Blow> overwatch;
	std::string unfollowed;
};

/// The move before a melee attack or a Skirmisher's shot; an ordinary shot has none.
struct Leg
{
	BattleHex from = BattleHex::INVALID;
	int distance = 0;
	int voluntaryFlight = 0;
	BattleHex aim = BattleHex::INVALID; ///< the hex the attack is aimed at; invalid: where the defender stands
	/// Where the move pauses for an Overwatch shot or an obstacle, in order; empty when nothing waits on the way.
	std::vector<BattleHex> path;
	std::vector<Hazard> hazards;
	/// The action asks a unit that strikes and returns to go back (makeMeleeAttack's returnAfterAttack).
	bool returns = true;
	MoveKind kind = MoveKind::ATTACK_APPROACH;
};

/// What the action deals beside the blows' own victims, in the order the server deals it.
enum class ShareKind : uint8_t
{
	AREA, ///< the same blow on a further unit: a breath, a multi-hex or area attack, a spell-like shot's area
	JUMP, ///< Storm Herald: the shot jumps on to the nearest enemies, on its own base roll
	CLEAVE, ///< a half-damage blow on an enemy next to one the blow destroyed, once an activation
	RAIN ///< Rain of Arrows: a part of the damage the volley dealt to its target, on the enemy beside it
};

struct Share
{
	ShareKind kind = ShareKind::AREA;
	uint32_t victim = 0; ///< AREA only; the walk picks the other kinds' victims as the server does
	int ofBlow = 0; ///< the blow it follows: RAIN follows the last
	int percentOfDealt = 100; ///< RAIN: the part of what the volley dealt to its target
	int jumps = 0; ///< JUMP: how many further enemies the shot strikes
	bool immune = false; ///< AREA of a spell-like shot: the victim is immune to its spell's damage

	bool operator==(const Share &) const = default;
};

/// A spell the server may cast once a blow lands (attackCasting), read from the live units.
struct AfterHitSpell
{
	SpellID spell;
	int32_t level = 0;
	bool certain = false; ///< its chance is whole: it lands without a roll that could fail

	bool operator==(const AfterHitSpell &) const = default;
};

struct Engagement
{
	uint32_t attacker = 0;
	uint32_t defender = 0;
	Leg leg;
	std::vector<Blow> blows;
	std::vector<Share> shares;
	/// Not empty: this attack is not described yet, and consumers keep their own path.
	std::string unsupported;
	/// True when `unsupported` acts before the attacker's first blow lands (spell before attack,
	/// or an unfollowed move path), so the one-blow fallback has no honest number.
	bool actsBeforeFirstBlow = false;
	/// The after-hit spells of the attacker's blows, then of the defender's, for blows of the
	/// kind `afterHitRanged` names; read once, when the attack is described.
	std::array<std::vector<AfterHitSpell>, 2> afterHit;
	bool afterHitRanged = false;
	/// Relentless Assault: the percent the attacker's own blows add against the first unit they
	/// strike, `relentlessTarget`; a blow on any other unit adds none.
	int relentlessPercent = 0;
	uint32_t relentlessTarget = 0;
	/// What a side's blows deal may come back to it or heal it: Fire Shield, Arcane Reprisal
	/// or Life Drain. The forecast then also walks both sides' blows at the same end.
	bool coupled = false;

	bool supported() const { return unsupported.empty(); }
};

/// Which end of each blow's range a walk takes, seen from the action's attacker;
/// the defender's blows take the opposite end. LOW and HIGH also give each side's
/// chances their worst and best outcome: Luck, a Death Blow and a hero's double damage.
/// BOTH_LOW and BOTH_HIGH take the same end for both sides' blows and chances.
enum class Roll : uint8_t { LOW, MID, HIGH, BOTH_LOW, BOTH_HIGH };

/// The roll the top of a forecast range needs, beyond the damage roll itself.
enum class Chance : uint8_t { NONE, LUCK, DOUBLE_DAMAGE };

struct BlowOutcome
{
	Blow blow;
	DamageEstimation range;
	int64_t damage = 0;
	int64_t kills = 0;
	bool lucky = false;
	bool unlucky = false;
	bool doubled = false; ///< a Death Blow or the fighting hero's double damage
};

/// What the shares of one side's blows did to a unit other than the two.
struct SharedHit
{
	uint32_t victim = 0;
	bool attackers = true; ///< dealt by the attacker's blows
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
	int rolls = 0; ///< after-hit rolls met, when the walk rolls them
	std::vector<std::string> landed; ///< what the rolls that landed were called
	std::vector<SharedHit> shared;
	/// Not empty: why no forecast range can hold what the server does after this walk's rolls
	/// (a cause below), though the walk itself follows the server.
	std::string unshown;
	/// A unit that rises again (Rebirth) was dead in the walk before a blow it strikes or meets:
	/// what follows is not what the server does, and the forecast is not shown.
	bool rose = false;
	/// Health-fraction rules tripped on the struck units after the first blow (firstOnly probes).
	int healthFlips = 0;
};

/// The most kill thresholds of a first blow a forecast walks: where, within its range, the blow
/// and what it sends back kill one more creature of any unit they strike.
constexpr int MAX_THRESHOLDS = 8;
/// The most walks a forecast adds to find those thresholds and walk them; beyond them it is not shown.
constexpr int MAX_THRESHOLD_WALKS = 96;
/// Something rolled before the attacker's first blow, in an engagement whose blows send damage
/// back: the blow's kill thresholds move with that roll.
inline constexpr const char * BEFORE_FIRST_BLOW = "a strike before the first blow";
/// A blow after the first sent damage back, and another blow came between them, a blow followed
/// it, or what came back was capped by the health left: the outcome no longer grows with the rolls.
inline constexpr const char * SENT_BACK_LATER = "damage sent back by a later blow";
/// The first blow both heals its striker and sends damage back at it.
inline constexpr const char * HEALS_AND_BURNS = "a blow that heals and burns its striker";
/// The cause a forecast with more outcomes than it walks is not shown for.
inline constexpr const char * TOO_MANY_OUTCOMES = "too many outcomes";
/// The cause a forecast whose walk met a unit rising again is not shown for.
inline constexpr const char * RISES_AGAIN = "a unit rising again before a later blow";

struct SharedRange
{
	uint32_t victim = 0;
	bool attackers = true;
	DamageEstimation range;
};

struct Forecast
{
	DamageEstimation dealt;
	DamageEstimation taken;
	Chance dealtTop = Chance::NONE; ///< what the top of `dealt` needs
	Chance takenTop = Chance::NONE;
	/// The after-hit chance an end of `dealt` needs: a spell cast after an attack or Freezing
	/// Touch; "chance effects" when it needs several. Empty when the range needs none.
	std::string dealtEffect;
	std::string takenEffect;
	/// False: a walk met more after-hit rolls than a forecast spans, or the first blow's kill
	/// thresholds make more outcomes than it walks, and the range is not shown.
	bool spanned = true;
	std::string unspanned; ///< why not
	/// Non-empty when estimateMelee/estimateVolley/estimateSkirmish fell back (refusal or unspanned cause).
	std::string refusal;
	/// True when the fallback has no honest number because the refusal acts before the first blow.
	bool notForecast = false;

	std::vector<SharedRange> shared;
};

/// When a defender answers a melee attack, as doAttackAction decides from the units as they are.
struct MeleeAnswers
{
	bool firstStrike = false;
	bool strikesFirst = false;
	bool retaliates = false;
	bool firstDefiant = false;
	bool retaliationDefiant = false;
	bool fearless = false;
	int fearlessChance = 0;
};

/// Melee answer predicates shared by the engagement description and BattleRetaliationPreview.
DLL_LINKAGE MeleeAnswers meleeAnswers(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & answerer,
	const BattleAttackInfo & opening, bool answerable);

/// Melee blows or shots of one action: the unit's attacks and those its fighting hero grants.
/// A ranged blow is also gated on the shots the actor still has.
DLL_LINKAGE int blowCount(const CBattleInfoCallback & battle, const Unit & attacker, BattleSide side, bool ranged);
/// The side whose action an attack of `unit` is, the side `blowCount` counts for: its own under
/// Berserk, whose attack the server forces, otherwise the side that controls it.
DLL_LINKAGE BattleSide blowSide(const CBattleInfoCallback & battle, const Unit & unit);
/// The shots a volley fires at most: its blows, limited by the shots the shooter has left.
DLL_LINKAGE int volleyShots(const CBattleInfoCallback & battle, const Unit & shooter);
/// An ordinary melee attack from `leg.from` on `defender`. `side`: the side whose action it is
/// (it counts the blows its hero grants); NONE: the side controlling the attacker.
DLL_LINKAGE Engagement meleeEngagement(const CBattleInfoCallback & battle, const Unit & attacker,
	const Unit & defender, const Leg & leg, BattleSide side = BattleSide::NONE);
/// An ordinary volley of `shooter` at `target`, aimed at `aim` (invalid: where the target stands).
DLL_LINKAGE Engagement rangedEngagement(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target,
	BattleHex aim = BattleHex::INVALID, BattleSide side = BattleSide::NONE);
/// A Skirmisher's move to `leg.from` and its volley from there, at the perk's damage.
DLL_LINKAGE Engagement skirmishEngagement(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target,
	const Leg & leg);
/// The attack is enchanted: every blow of the attacker's own adds `percent`, no answer does.
DLL_LINKAGE void enchant(Engagement & engagement, int percent);
/// The only conversion from a blow to the facts its damage is calculated from.
DLL_LINKAGE BattleAttackInfo blowInfo(const Blow & blow, const Unit & actor, const Unit & victim);
/// Plays the blows on copies of the engagement's two units; the battle is not changed.
/// Without `chances`, only certain outcomes such as Perfect Fortune are struck. `landing`
/// rolls the after-hit chances and lands those whose bit is set, one bit each in the order
/// they come; without it no after-hit chance is rolled.
/// Sees the two units as each blow (one packet of the server) meets them, then once more when
/// the walk is over, and through `walked` any other unit the walk plays a copy of (null: the
/// walk has not touched it). `firstStruck` sets what the attacker's first blow strikes, held
/// within its range; `firstOnly` ends the walk once that blow and what it sends back are over.
using WalkedLookup = std::function<const CUnitState *(uint32_t unit)>;
using BlowObserver = std::function<void(const CUnitState & attacker, const CUnitState & defender, const WalkedLookup & walked)>;
DLL_LINKAGE Outcome walk(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender, Roll roll, bool chances = true, std::optional<uint32_t> landing = std::nullopt,
	const BlowObserver * observer = nullptr, std::optional<int64_t> firstStruck = std::nullopt, bool firstOnly = false);
/// The envelope of the low and the high walks, over every way the after-hit chances can
/// land, and what each end needs.
DLL_LINKAGE Forecast forecast(const CBattleInfoCallback & battle, const Engagement & engagement,
	const Unit & attacker, const Unit & defender);
/// A melee forecast for `firstBlow` (attacker, defender, attackerPos, charge and flight) aimed
/// at `aim`: the engagement's envelope when it is described, otherwise the one-blow estimate.
DLL_LINKAGE Forecast estimateMelee(const CBattleInfoCallback & battle, const BattleAttackInfo & firstBlow,
	BattleHex aim = BattleHex::INVALID);
/// A volley forecast: the engagement's envelope when it is described, otherwise one shot's
/// estimate repeated for every shot the shooter has, up to what the target has left.
DLL_LINKAGE Forecast estimateVolley(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target,
	int enchantedPercent = 0);
/// What an attack not described yet deals beside its target, as it was estimated before
/// descriptions: one blow of `hit`'s attacker on each further unit its area strikes at `aim`.
DLL_LINKAGE std::vector<SharedRange> estimateShares(const CBattleInfoCallback & battle, const BattleAttackInfo & hit,
	BattleHex aim);

/// A Skirmisher forecast: the engagement's envelope when it is described, otherwise one shot's
/// estimate from `leg.from` repeated for every shot.
DLL_LINKAGE Forecast estimateSkirmish(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target,
	const Leg & leg, int enchantedPercent = 0);
}

VCMI_LIB_NAMESPACE_END
