/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"
#include "EngagementCache.h"
#include "EngagementEvents.h"
#include "EngagementUnit.h"
#include "../ArcaneReprisal.h"
#include "../LuckStrikesSpent.h"
#include "../UnitShieldState.h"

#include <functional>

VCMI_LIB_NAMESPACE_BEGIN

/// What the walk's own files share: the state one walk carries from blow to blow, and the
/// steps of a blow that its shares strike again.
namespace battle::engagement::walking
{
/// The once-a-battle outcomes each side may still spend during one walk, and what its
/// strikes so far used up of the round's Luck: Serendipity goes with the side that controls
/// the striker, Gambler and a carried gift with the side that owns it.
struct EngagementFortune
{
	std::array<bool, 2> perfectFortune{true, true};
	std::array<bool, 2> negativeLuckIgnored{false, false};
	std::array<LuckStrikesSpent, 2> strikes{};
};

/// The chances the blow just struck rolled, which its further hits share.
struct EngagementStruck
{
	bool lucky = false;
	bool unlucky = false;
	bool deathBlow = false;
	bool doubleDamage = false;
	int64_t sampledBase = -1; ///< Storm Herald: the base roll the shot and its jumps share
	int relentlessPercent = 0; ///< what Relentless Assault added to the blow, and adds to its further victims
};

/// One unit a blow struck, as the server's payload records it for the attack-event reactions.
struct EngagementTarget
{
	uint32_t unit = 0;
	int64_t damage = 0; ///< what the hit took, capped at what the unit had
	int64_t beforeDefense = 0; ///< the same hit with the unit's defences ignored, scaled as the server scales it
	int64_t healthBefore = 0;
	int64_t kills = 0;
	bool harvest = false; ///< the struck unit qualified for Soul Harvest before the hit
	bool judged = false; ///< the hit is one Divine Retribution records on its attacker
	bool stand = false; ///< Last Stand saved the unit from this hit
};

/// A reaction makeAttack collected before its blow landed, to run once the blow is over.
struct EngagementReaction
{
	events::Held held;
	uint32_t self = 0;
	uint32_t other = 0;
};

/// What a walk spends and carries from one blow to the next, beside each unit's own state.
/// Arrays of two name the attacker first, then the defender, unless they say otherwise.
struct EngagementSpent
{
	EngagementFortune fortune;
	std::array<bool, 2> answersLost{false, false}; ///< No Quarter took the unit's retaliations
	std::array<bool, 2> lastStand{false, false}; ///< each battle side's Armorer Last Stand
	std::array<bool, 2> gaze{false, false}; ///< a Paralyzing Gaze token waits on the unit
	std::array<bool, 2> defiant{false, false}; ///< each battle side's Armorer Defiant, used this walk
	int64_t previousDamage = 0;
	int64_t shotKills = 0; ///< creatures the attacker's own blows killed, spells after them aside
	std::optional<bool> barrage; ///< whether a Relentless Barrage goes on, once its first blow is met
	bool provokerFrozen = false; ///< the previous blow's victim was Frozen before it
	bool cartPoison = false; ///< the attacker's Venom Poison landed: its later shots poison no more
	bool ended = false; ///< Last Stand ended the attacker's activation
	std::vector<uint32_t> stood; ///< the units Last Stand saved: they Defend from then on
	std::optional<int64_t> firstStruck; ///< what the attacker's first blow strikes, when it is set
	bool firstMet = false; ///< the attacker's first blow has struck
	bool firstOnly = false; ///< the walk ends once that blow is over
	bool sentBack = false; ///< the blow after the first sent damage back at its striker
	bool rose = false; ///< a hit destroyed a unit that rises again (Rebirth)
	/// Optional hook to spend Charge on a per-walk Order copy right after the primary hit.
	std::function<void(const Unit &, const Blow &)> onPrimaryHit;
	/// Which after-hit rolls land, one bit each in the order they come; empty: none is rolled.
	std::optional<uint32_t> landing;
	EngagementStruck struck;
	/// The blow being struck: whom it hit, the reactions it collected, the enemies it destroyed.
	std::vector<EngagementTarget> targets;
	std::vector<EngagementReaction> reactions;
	std::vector<uint32_t> destroyed;
	/// Arcane Reprisal's strikes back for the blow's hits, sent once its packet is over.
	std::vector<arcaneInspiration::Reprisal> reprisals;
	/// The blow's Unbroken Vow casualty quotas, one for each unit it strikes (one packet's AttackContext).
	std::map<uint32_t, VowCasualtyQuota> vow;
	const BlowObserver * observer = nullptr;
};

/// The once-a-blow states a hit uses up, judged before it lands.
struct EngagementConsumed
{
	bool frozen = false;
	bool shatter = false;
	bool bastion = false;
};

int64_t engagementPick(const DamageRange & range, Roll roll, bool attackersBlow);
/// Whether a blow of the attacker's side, or of the defender's, takes the high end in this walk.
bool engagementHigh(Roll roll, bool attackersBlow);
/// The outcome a blow's chances take: the best for its side, the worst, or (empty) only what is certain.
std::optional<bool> engagementFavoured(Roll roll, bool chances, bool attackersBlow);
std::optional<size_t> engagementSideIndex(BattleSide side);
void engagementChances(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, std::optional<bool> favoured, EngagementFortune & fortune, BattleAttackInfo & info);
EngagementConsumed engagementConsumed(const CBattleInfoCallback & battle, const BattleAttackInfo & info,
	const CUnitState & victim);
std::optional<int64_t> engagementLastStand(const CBattleInfoCallback & battle, const BattleAttackInfo & info,
	const CUnitState & victim, int64_t struck, std::array<bool, 2> & spent, const DamageContext & context);
cache::UnitFacts engagementFacts(const CBattleInfoCallback & battle, const Unit & unit);
/// The server's conditions for a blow, judged on the units as they are at that moment.
bool engagementGateHolds(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, int64_t previousDamage, bool answersLost, int64_t killed);
/// A stack the server leaves to rise again (Rebirth) once it is destroyed.
bool walkRises(const CUnitState & unit);
/// Bulwark sends part of what a Defending victim's hit took back at its striker.
void engagementReflect(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow,
	const BattleAttackInfo & info, CUnitState & actor, CUnitState & victim, const std::vector<EngagementTarget> & targets,
	bool attackersBlow, Outcome & outcome);
/// What the walk reads around one blow to tell a forecast it cannot span the outcome (Outcome::unshown).
struct EngagementWatch
{
	bool first = false; ///< the attacker's first blow
	bool tonic = false; ///< the Tent's tonic waits to heal the striker
	int64_t strikerHealth = 0;
	size_t before = 0; ///< the blows struck before it
};
EngagementWatch walkWatchBefore(const Engagement & engagement, const Blow & blow, const CUnitState & actor,
	const EngagementSpent & spent, Outcome & outcome);
void walkWatchHit(const CBattleInfoCallback & battle, const EngagementWatch & watch, const Blow & blow,
	const CUnitState & actor, const CUnitState & victim, const EngagementSpent & spent, Outcome & outcome);
void walkWatchAfter(const EngagementWatch & watch, const CUnitState & actor, EngagementSpent & spent, Outcome & outcome);
/// Counts what a hit did: on the two as dealt or taken, on any other unit by unit and side.
void walkRecord(const Engagement & engagement, Outcome & outcome, uint32_t victim, bool attackers, int64_t damage,
	int64_t kills);

/// The units one walk plays: the two, and the further units its shares strike.
class EngagementParty
{
	const CBattleInfoCallback & battle;
	std::map<uint32_t, std::unique_ptr<WalkedUnit>> others;

public:
	const Engagement & engagement;
	WalkedUnit & attacker;
	WalkedUnit & defender;

	EngagementParty(const CBattleInfoCallback & battle, const Engagement & engagement, WalkedUnit & attacker,
		WalkedUnit & defender);
	/// The unit as the walk plays it; null when the battle does not have it.
	WalkedUnit * get(uint32_t id);
	/// A live unit as the walk has it now.
	const Unit & current(const Unit & live);
	/// The walk's copy of a unit, without making one; null when it has none.
	const CUnitState * walked(uint32_t id) const;
};

/// Whether blow `index` meets a unit the walk has dead that the server raised again: its victim,
/// a further victim it strikes for certain, or the actor of a blow that is no answer.
bool engagementRisen(const Engagement & engagement, int index, const Blow & blow, const WalkedUnit * actorUnit,
	const WalkedUnit * victimUnit, const EngagementParty & party);

/// Armorer Defiant lets `unit` answer despite No Quarter or a Paralyzing Gaze token, once a
/// round for its side: true when it does so now.
bool engagementDefiant(const CBattleInfoCallback & battle, const Unit & unit, bool usable, EngagementSpent & spent);
/// What a landed blow leaves on the units the walk plays, as makeAttack sends it once the packet
/// is applied: Vicarious Redemption's shields, the primary strike's plans, the Tent's tonic,
/// Arcane Reprisal, the striker's fields and effects, and No Quarter. `temporaryBefore`: the
/// victim's temporary Health before the blow.
void engagementAftermath(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow,
	const BattleAttackInfo & info, WalkedUnit & actorUnit, WalkedUnit & victimUnit, int64_t temporaryBefore,
	EngagementSpent & spent, Outcome & outcome);
/// Vicarious Redemption once an event's hits are over (RedemptionEvent): each living unit with
/// the prayer gains a shield from its own creatures `kills` took, and under Communion of Saints
/// from its allies'. `kills`: each struck unit and the creatures it lost.
void engagementRedemption(const CBattleInfoCallback & battle, EngagementParty & party,
	const std::vector<std::pair<uint32_t, int64_t>> & kills);
/// Focus Magic's payment for a shot (consumeAcceptedStrike), after the blow's afterAttack.
void engagementFocusPaid(const Blow & blow, WalkedUnit & actorUnit);

/// The attacker's way to its attack hex, pause by pause as moveStack resolves it: the Overwatch
/// shots, then the obstacles under the mover. The mover stands where it pauses, then at the hex
/// it attacks from. False: the move ends there, and the attack with it.
bool engagementPath(const CBattleInfoCallback & battle, const Engagement & engagement, EngagementParty & party, Roll roll,
	bool chances, EngagementSpent & spent, Outcome & outcome);
/// Strike and return once the blows are over: the attacker goes back the way returnAfterMeleeStrike
/// takes it, when it still can.
void engagementReturn(const CBattleInfoCallback & battle, const Engagement & engagement, EngagementParty & party,
	BattleHex start, const EngagementSpent & spent);

/// A hit as makeAttack's applyBattleEffects strikes it: its range, Last Stand, what it uses up,
/// and the payload entry and reactions of its victim. The caller ends what the hit ends.
struct EngagementHit
{
	BlowOutcome made;
	EngagementConsumed consumed;
	bool stand = false;
};
EngagementHit engagementHit(const CBattleInfoCallback & battle, const Engagement & engagement, const Blow & blow,
	const BattleAttackInfo & info, WalkedUnit & victimUnit, Roll roll, bool attackersBlow, EngagementSpent & spent);
/// Strikes one admitted blow as makeAttack does: its own hit, the further hits of the same packet,
/// what the blow ends and uses up, Bulwark's reflection, the spells after the attack, then the
/// attack-event reactions. `index`: the blow's place in the description, -1 for a blow the walk
/// made up (a pre-emptive strike on a ward, Cleave). Returns the blow's own hit.
BlowOutcome engagementStrike(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow, int index,
	WalkedUnit & actorUnit, WalkedUnit & victimUnit, Roll roll, bool chances, EngagementSpent & spent, Outcome & outcome);
/// The pre-emptive strikes before a blow, each with its place in the description (-1: made up).
using EngagementPreempts = std::vector<std::pair<int, Blow>>;
/// Makes the pre-emptive strikes; false: the blow they answer is no longer made.
bool engagementPreempts(const CBattleInfoCallback & battle, EngagementParty & party, const EngagementPreempts & preempts,
	Roll roll, bool chances, EngagementSpent & spent, Outcome & outcome);
/// The further hits of blow `index` in the same packet, in makeAttack's order: Storm Herald's
/// jumps, then the blow's further victims. `blow` is the blow as struck, its victim resolved.
void engagementShares(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow, int index, Roll roll,
	EngagementSpent & spent, Outcome & outcome);
/// Cleave, makeAttack's last step after a melee blow that destroyed enemies.
void engagementCleave(const CBattleInfoCallback & battle, EngagementParty & party, const Blow & blow, Roll roll, bool chances,
	EngagementSpent & spent, Outcome & outcome);
/// Collects the reactions of `unit` to `event` against `other`, before the blow lands.
void engagementCollect(const CBattleInfoCallback & battle, const CUnitState & unit, CombatEventType event, uint32_t other,
	std::vector<EngagementReaction> & into);
/// Runs the collected reactions once the blow is over, the lowest priority first (runEventTriggers).
void engagementReact(const CBattleInfoCallback & battle, EngagementParty & party, std::vector<EngagementReaction> reactions,
	const std::vector<EngagementTarget> & targets, bool ranged, Roll roll, bool chances, Outcome & outcome);
/// Rain of Arrows, once the volley is over.
void engagementRain(const CBattleInfoCallback & battle, EngagementParty & party, const Share & share, Outcome & outcome);
}

VCMI_LIB_NAMESPACE_END
