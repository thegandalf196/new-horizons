/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

#include <functional>

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
/// While one lives on this thread, describing and walking attacks keep what they read that
/// does not depend on the destination hex: one AI decision, or one hovered target. Entries
/// are keyed by the units with their state and bonus versions and by the battle's round and
/// activation, so a unit that changed is read again.
class DLL_LINKAGE DescriptionScope
{
public:
	DescriptionScope();
	~DescriptionScope();
	DescriptionScope(const DescriptionScope &) = delete;
	DescriptionScope & operator=(const DescriptionScope &) = delete;
};

namespace cache
{
/// What a pair of units gives for one kind of attack, whatever the hex.
struct PairFacts
{
	/// Why the attack is not described, judged without the hex; empty when nothing is found.
	std::string unsupported;
	bool actsBeforeFirstBlow = false;
	/// The after-hit spells of the attacker's blows, then of the defender's.
	std::array<std::vector<AfterHitSpell>, 2> afterHit;
};

/// What the battlefield holds for one round/activation, regardless of which unit or hex is queried.
struct BattleFacts
{
	std::array<bool, 2> hasCharge{};
	std::array<bool, 2> hasProtect{};
	std::array<bool, 2> hasBrace{};
	bool anyPathObstacles = false;
	bool anyOverwatch = false;
	CreatureID griffinId = CreatureID::NONE;
	CreatureID royalGriffinId = CreatureID::NONE;
};

/// What a walk asks of one unit before its first blow.
struct UnitFacts
{
	bool endable = false; ///< holds an effect a blow can end
	bool gaze = false; ///< a Paralyzing Gaze token waits on it
	bool reacts = false; ///< holds an attack-event reaction the walk follows
	std::string unfollowed; ///< names an attack-event reaction it holds that the walk does not follow
	bool hasMeleeArea = false; ///< holds any multi-hex, breath, or all-adjacent melee bonus
	bool hasRangedArea = false; ///< holds ranged area or spell-like attack bonuses
	bool faithWards = false; ///< an Unshakable Faith ward may still turn away an affliction
	bool divineFury = false; ///< activeOrderRiders(battle, &unit).fury
	bool returnsAfterStrike = false; ///< holds RETURN_AFTER_STRIKE
	bool pendingDreadCavalry = false; ///< battleHasPendingDreadCavalry(&unit)
	bool stationaryTrigger = false; ///< standing hex holds a non-Quicksand triggering obstacle
};

/// The leg-independent part of a melee engagement between one attacker and one defender.
struct MeleePairFacts
{
	uint32_t answererId = 0; ///< defender's id unless Protect redirects blow 0
	PairFacts facts; ///< pairFacts (merged with answerer if redirected)
	int relentlessPercent = 0;
	int blowCount = 1;
	int ferocityCount = 0;
	int ferocityKills = 1;
	bool attackerInvincible = false;
};

BattleFacts battle(const CBattleInfoCallback & battle);
PairFacts pair(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, bool ranged,
	const std::function<PairFacts()> & read);
UnitFacts unit(const CBattleInfoCallback & battle, const Unit & unit, const std::function<UnitFacts()> & read);
MeleePairFacts meleePair(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, BattleSide side,
	const std::function<MeleePairFacts()> & read);
}
}

VCMI_LIB_NAMESPACE_END
