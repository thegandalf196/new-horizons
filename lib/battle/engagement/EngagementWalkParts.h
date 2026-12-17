/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"
#include "EngagementCache.h"
#include "EngagementUnit.h"
#include "../LuckStrikesSpent.h"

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
	bool victimDestroyed = false; ///< the blow's own hit left its victim dead, not to return
	int relentlessPercent = 0; ///< what Relentless Assault added to the blow, and adds to its further victims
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
	bool ended = false; ///< Last Stand ended the attacker's activation
	/// Which after-hit rolls land, one bit each in the order they come; empty: none is rolled.
	std::optional<uint32_t> landing;
	/// The next blow shares its base roll with Storm Herald's jumps.
	bool jumping = false;
	EngagementStruck struck;
};

/// The once-a-blow states a hit uses up, judged before it lands.
struct EngagementConsumed
{
	bool frozen = false;
	bool shatter = false;
	bool bastion = false;
};

int64_t engagementPick(const DamageRange & range, Roll roll, bool attackersBlow);
std::optional<size_t> engagementSideIndex(BattleSide side);
void engagementChances(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, std::optional<bool> favoured, EngagementFortune & fortune, BattleAttackInfo & info);
EngagementConsumed engagementConsumed(const CBattleInfoCallback & battle, const BattleAttackInfo & info,
	const CUnitState & victim);
std::optional<int64_t> engagementLastStand(const CBattleInfoCallback & battle, const BattleAttackInfo & info,
	const CUnitState & victim, int64_t struck, std::array<bool, 2> & spent);
cache::UnitFacts engagementFacts(const CBattleInfoCallback & battle, const Unit & unit);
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
};

/// The shares of blow `index`, just struck, in makeAttack's order: Storm Herald's jumps, the
/// blow's further victims, then Cleave.
void engagementShares(const CBattleInfoCallback & battle, EngagementParty & party, int index, Roll roll, bool chances,
	EngagementSpent & spent, Outcome & outcome);
/// Rain of Arrows, once the volley is over.
void engagementRain(const CBattleInfoCallback & battle, EngagementParty & party, const Share & share, Outcome & outcome);
}

VCMI_LIB_NAMESPACE_END
