/*
 * HeroCommand.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "PassiveDivineMandate.h"

#include "../json/JsonNode.h"
#include "NewHorizonsHeroLuck.h"
#include "HeroCommandRules.h"
#include "HeroOrderWarcast.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

struct Bonus;
class CGHeroInstance;

/// Stable identifiers in the versioned New Horizons combat ruleset.
enum class HeroCommand : int8_t
{
	NONE = 0,
	CHARGE = 1,
	HOLD_THE_LINE = 2,
	// Legacy Order identifier. Frozen for save/wire decoding; not emitted by
	// the current partial Orders roster.
	ADVANCE = 3,
	// Legacy Doctrine identifiers. Numeric values are frozen for save/wire decoding;
	// current New Horizons rules never expose or issue them.
	AGGRESSIVE = 4,
	DEFENSIVE = 5,
	FOCUS_FIRE = 6,
	// The canonical Orders keep the original command identifiers intact and use
	// new values above the old decode-only range.  Value 7 intentionally remains
	// unused: older clients/tests treated it as an invalid command and the wire
	// gap makes accidental legacy reinterpretation impossible.
	RIPOSTE = 8,
	BRACE = 9,
	PROTECT = 10,
	FLANK = 11,
	SECOND_WIND = 12,
	FEINT = 13,
	VANGUARD = 14,
	SPREAD_OUT = 15,
	PRESS_THE_ATTACK = 16,
	STAND_READY = 17,
	VOLLEY = 18
};

namespace heroCommands
{
/// Stances are for the whole army. One is in force from the start of the battle, and it stays until the
/// hero chooses another one.
inline constexpr std::array STANCES{HeroCommand::HOLD_THE_LINE, HeroCommand::PRESS_THE_ATTACK,
	HeroCommand::SPREAD_OUT, HeroCommand::VOLLEY};
/// Orders have one target and last for the round. They leave the stance in force.
inline constexpr std::array ORDERS{HeroCommand::SECOND_WIND, HeroCommand::FOCUS_FIRE,
	HeroCommand::FEINT, HeroCommand::STAND_READY};
inline constexpr HeroCommand DEFAULT_OPENING_STANCE = HeroCommand::HOLD_THE_LINE;

constexpr bool isStance(HeroCommand command)
{
	return std::ranges::find(STANCES, command) != STANCES.end();
}
/// Orders for one friendly stack; Focus Fire marks an enemy instead.
constexpr bool aimsAtOwnStack(HeroCommand command)
{
	return command == HeroCommand::SECOND_WIND || command == HeroCommand::FEINT || command == HeroCommand::STAND_READY;
}
constexpr bool needsTarget(HeroCommand command)
{
	return command == HeroCommand::FOCUS_FIRE || aimsAtOwnStack(command);
}
/// These stances help only the stacks that stand where they stood when the round began.
constexpr bool needsUnmovedStack(HeroCommand command)
{
	return command == HeroCommand::HOLD_THE_LINE || command == HeroCommand::VOLLEY;
}
}

/// A value-only snapshot of the transient state created when an Order is issued.
/// It is deliberately independent of CStack pointers so it can be serialized in
/// saves and copied into client battle snapshots without exposing authority.
struct DLL_LINKAGE HeroOrderAnchor
{
	uint32_t unitId = std::numeric_limits<uint32_t>::max();
	int16_t position = -1;

	bool operator==(const HeroOrderAnchor &) const = default;

	template <typename Handler> void serialize(Handler & h)
	{
		h & unitId;
		h & position;
	}
};

struct DLL_LINKAGE HeroOrderState
{
	static constexpr uint32_t INVALID_UNIT_ID = std::numeric_limits<uint32_t>::max();
	static constexpr uint16_t MAX_HOLD_MAGICAL_REDUCTION_BASIS_POINTS = 5000;
	static constexpr uint16_t BASIS_POINTS_PER_PHYSICAL_PERCENT = 50;
	static constexpr int32_t MAX_STAFFBREAKER_EFFICIENCY_PERCENT = 2000; // the Warfare efficiency-bonus clamp

	/// Frozen new-policy Order potency and conditional recipient riders.
	std::optional<newHorizonsPassiveDivineMandate::Policy> passiveDivineMandate;
	HeroCommand command = HeroCommand::NONE;
	int32_t issuedRound = 0;
	uint32_t primaryTargetUnitId = INVALID_UNIT_ID;
	bool secondWindActive = false;
	std::vector<uint32_t> holdBrokenUnitIds;
	std::vector<HeroOrderAnchor> anchors;
	/// Iron Discipline's magical reduction, captured as basis points when Hold is issued.
	/// Basis points preserve exactly half of an odd integer physical reduction value.
	uint16_t holdMagicalReductionBasisPoints = 0;
	/// Sacred Command's attribute-efficiency increment, captured when this Order is issued.
	int32_t sacredCommandEfficiencyBonusPercent = 0;
	/// Knightly Sequence's additional attribute-efficiency increment, captured when this Order is issued.
	int32_t knightlySequenceEfficiencyBonusPercent = 0;
	/// Original friendly recipients: scheduled expiry, not benefit consumption.
	std::vector<uint32_t> royalStandardRecipientUnitIds;
	/// Original Divine follow-up recipients and monotonic completed carry activations.
	std::vector<uint32_t> divineDisciplineRecipientUnitIds;
	std::vector<uint32_t> divineDisciplineCompletedUnitIds;
	/// The shared carry ledger was captured by Iron Will, not a Divine allowance.
	bool ironWillLifetime = false;
	/// Frozen first-action intersection for this second Order only.
	std::vector<uint32_t> crownAndAltarRecipientUnitIds;
	int32_t crownAndAltarFocusFirePercent = 0;
	uint16_t crownAndAltarHoldReductionBasisPoints = 0;
	std::optional<newHorizonsHeroLuck::Receipt> heroLuck;
	std::optional<newHorizonsHeroLuck::Receipt> heroMorale;
	uint32_t heroMoraleActionGrantId = 0;
	int32_t heroicSpiritEfficiencyBonusPercent = 0;
	int32_t battlePlanEfficiencyBonusPercent = 0;
	/// Warcasting snapshot captured at commit (HeroOrderWarcast.h); empty without the Skill.
	heroCommands::WarcastSnapshot warcast;
	static constexpr uint8_t WARCAST_KINDLED = heroCommands::WarcastSnapshot::KINDLED;
	static constexpr uint8_t WARCAST_OPENING = heroCommands::WarcastSnapshot::OPENING;
	static constexpr uint8_t WARCAST_WARDED = heroCommands::WarcastSnapshot::WARDED;
	static constexpr uint8_t WARCAST_STEEL = heroCommands::WarcastSnapshot::STEEL;
	int warcastPercentFor(uint32_t unitId) const { return warcast.percentFor(unitId); }
	void validateWarcastShape() const;
	/// Yog's Staffbreaker stacks consumed by this Order, captured as percentage points.
	int32_t staffbreakerEfficiencyBonusPercent = 0;
	bool luckyDay() const { return heroLuck && heroLuck->has(newHorizonsHeroLuck::Proc::LuckyDay); }
	template<typename Handler> void validateHeroLuckSerialization(Handler & h) const
	{
		validateHeroLuckReceipts();
	}

	bool crownAndAltarAppliesTo(uint32_t unitId) const
	{
		return std::binary_search(crownAndAltarRecipientUnitIds.begin(), crownAndAltarRecipientUnitIds.end(), unitId);
	}

	/// Iron Discipline's Magic Resistance for one recipient of Hold the Line, in basis points.
	int holdMagicalReductionFor(uint32_t unitId) const
	{
		const int basisPoints = crownAndAltarAppliesTo(unitId)
			? crownAndAltarHoldReductionBasisPoints : holdMagicalReductionBasisPoints;
		const int percent = warcastPercentFor(unitId);
		return percent > 0 ? std::min(10000, basisPoints + basisPoints * percent / 100) : basisPoints;
	}

	/// Whether this command can concern a stack of its own side at all: an Order for one friendly stack
	/// concerns no other.
	bool covers(uint32_t unitId) const
	{
		return !heroCommands::aimsAtOwnStack(command) || primaryTargetUnitId == unitId;
	}

	bool scheduledFor(uint32_t unitId, int32_t currentRound) const
	{
		if(!covers(unitId))
			return false;
		return currentRound == issuedRound || (currentRound > issuedRound
			&& std::binary_search(divineDisciplineRecipientUnitIds.begin(), divineDisciplineRecipientUnitIds.end(), unitId)
			&& (carriedForWholeRound() ? currentRound == issuedRound + 1
				: !std::binary_search(divineDisciplineCompletedUnitIds.begin(), divineDisciplineCompletedUnitIds.end(), unitId)));
	}

	bool hasScheduledRecipients(int32_t currentRound) const
	{
		if(carriedForWholeRound())
			return standsInRound(currentRound);
		return currentRound == issuedRound || (currentRound > issuedRound
			&& divineDisciplineCompletedUnitIds.size() < divineDisciplineRecipientUnitIds.size());
	}

	/// Feint and Stand Ready are about what enemies do in their own activations, so a stack that keeps one
	/// has it for the whole next round. Other carried Orders end with the stack's next activation.
	bool carriedForWholeRound() const { return command == HeroCommand::FEINT || command == HeroCommand::STAND_READY; }
	/// For how many rounds, this one included, the effects that the Order puts on its stack last.
	int32_t effectRounds() const { return divineDisciplineRecipientUnitIds.empty() ? 1 : 2; }

	/// Whether this Order may still be in its side's collection in `currentRound`: it stands for its round,
	/// or longer when it was issued with carry recipients. Another carried Order stays for the rest of the round in which the last of them completes.
	bool standsInRound(int32_t currentRound) const;

	bool completeDisciplineActivation(uint32_t unitId, int32_t currentRound);

	template <typename Handler> void validateRoyalStandardSerialization(Handler & h) const
	{
		validateHeroLuckSerialization(h);
	}

	/// Combined Divine Mandate efficiency used by existing Order formulas.
	int32_t divineMandateEfficiencyBonusPercent() const
	{
		return battlePlanEfficiencyBonusPercent + heroicSpiritEfficiencyBonusPercent + sacredCommandEfficiencyBonusPercent + knightlySequenceEfficiencyBonusPercent
			+ staffbreakerEfficiencyBonusPercent
			+ (passiveDivineMandate
				? newHorizonsPassiveDivineMandate::orderEfficiencyPercent(*passiveDivineMandate) : 0);
	}

	bool operator==(const HeroOrderState &) const = default;

	bool containsHoldBroken(uint32_t unitId) const
	{
		return std::binary_search(holdBrokenUnitIds.begin(), holdBrokenUnitIds.end(), unitId);
	}

	/// Hold the Line and Volley: the stack still stands where it stood when the round began.
	bool isHoldTheLineRecipient(uint32_t unitId, int16_t position, int32_t currentRound) const
	{
		if(!heroCommands::needsUnmovedStack(command) || !scheduledFor(unitId, currentRound)
			|| containsHoldBroken(unitId))
			return false;
		const auto * anchor = anchorFor(unitId);
		return anchor && anchor->position == position;
	}

	const HeroOrderAnchor * anchorFor(uint32_t unitId) const
	{
		const auto it = std::find_if(anchors.begin(), anchors.end(), [unitId](const HeroOrderAnchor & anchor)
		{
			return anchor.unitId == unitId;
		});
		return it == anchors.end() ? nullptr : &*it;
	}

	void validateShape() const;

private:
	void validateHeroLuckReceipts() const;

	template <typename Handler> void validateSerializationPreflight(Handler & h) const
	{
		validateHeroLuckSerialization(h);
		validateRoyalStandardSerialization(h);
		if(h.saving)
			validateShape();
	}

public:
	template <typename Handler> void serialize(Handler & h)
	{
		validateSerializationPreflight(h);
		h & heroicSpiritEfficiencyBonusPercent;
		h & command;
		h & issuedRound;
		h & primaryTargetUnitId;
		h & secondWindActive;
		h & holdBrokenUnitIds;
		h & anchors;
		h & holdMagicalReductionBasisPoints;
		h & sacredCommandEfficiencyBonusPercent;
		h & knightlySequenceEfficiencyBonusPercent;
		h & crownAndAltarRecipientUnitIds;
		h & crownAndAltarFocusFirePercent;
		h & crownAndAltarHoldReductionBasisPoints;
		h & divineDisciplineRecipientUnitIds;
		h & divineDisciplineCompletedUnitIds;
		h & royalStandardRecipientUnitIds;
		h & ironWillLifetime;
		h & heroLuck;
		h & heroMorale;
		h & heroMoraleActionGrantId;
		bool present = passiveDivineMandate.has_value();
		h & present;
		if(present)
		{
			if(!h.saving)
				passiveDivineMandate.emplace();
			h & passiveDivineMandate->rank;
			h & passiveDivineMandate->perks;
		}
		else if(!h.saving)
			passiveDivineMandate.reset();
		h & battlePlanEfficiencyBonusPercent;
		warcast.serializeAppended(h);
		h & staffbreakerEfficiencyBonusPercent;
		validateHeroLuckSerialization(h);
		if(!h.saving)
			validateShape();
	}
};

namespace newHorizonsShieldMaster
{
constexpr char SKILL[] = "new-horizons:armorer";
constexpr char PERK[] = "new-horizons:armorer.shieldMaster";
}

namespace newHorizonsIronDiscipline
{
constexpr char SKILL[] = "new-horizons:armorer";
constexpr char PERK[] = "new-horizons:armorer.ironDiscipline";
constexpr uint16_t BASIS_POINTS_PER_PHYSICAL_PERCENT = HeroOrderState::BASIS_POINTS_PER_PHYSICAL_PERCENT;
}

namespace heroCommands
{
DLL_LINKAGE bool sameIssuance(const HeroOrderState & previous, const HeroOrderState & next);
/// Stances and Orders (HeroCommandRules.h). Versions 1 to 4 had the retired Orders; no save that still
/// loads carries them.
constexpr int CURRENT_RULESET_VERSION = 5;
/// Everything a hero can choose: the stances, then the Orders.
inline constexpr std::array<HeroCommand, 8> CANONICAL_COMMANDS{
	HeroCommand::HOLD_THE_LINE,
	HeroCommand::PRESS_THE_ATTACK,
	HeroCommand::SPREAD_OUT,
	HeroCommand::VOLLEY,
	HeroCommand::SECOND_WIND,
	HeroCommand::FOCUS_FIRE,
	HeroCommand::FEINT,
	HeroCommand::STAND_READY};
constexpr int MIN_EFFECT_PERCENT = -90;
constexpr int MAX_EFFECT_PERCENT = 200;
/// Arithmetic safety bound, not a gameplay balance target.
constexpr double MAX_TARGETED_COEFFICIENT = 1000000;
DLL_LINKAGE std::string key(HeroCommand command);
DLL_LINKAGE bool isDoctrine(HeroCommand command);
DLL_LINKAGE bool valid(HeroCommand command);
/// Rules must have passed validateRules; the identifiers of retired commands are never supported.
DLL_LINKAGE bool supportedByRules(const JsonNode & rules, HeroCommand command);
/// Whether this is a stance or an Order that a hero can choose; false for the identifiers of retired ones.
DLL_LINKAGE bool isActive(HeroCommand command);
/// Whether the captured rules have stances and Orders.
DLL_LINKAGE bool isCanonicalRules(const JsonNode & rules);
/// Empty rules mean legacy gameplay. Unsupported or malformed nonempty rules fail closed.
DLL_LINKAGE void validateRules(const JsonNode & rules);
DLL_LINKAGE int coefficient(const JsonNode & effect, int attack, int defense);
/// Apply the issued Order's positive-Luck snapshot after the ordinary formula.
/// Companion perks and existing downstream caps remain the caller's concern.
DLL_LINKAGE int orderPotency(int value, const HeroOrderState & state, const JsonNode & magicRules);
/// Scale intrinsic potency only, retaining the already computed companion increment.
DLL_LINKAGE int orderPotency(int intrinsicValue, int valueWithCompanions,
	const HeroOrderState & state, const JsonNode & magicRules);
/// Evaluate an Order formula for a hero, scaling only its Attack/Defense-derived
/// terms by the hero's New Horizons Command rank (100/110/120/130%).
DLL_LINKAGE int coefficient(const JsonNode & effect, const CGHeroInstance & hero);
/// Add the captured Divine Mandate efficiency bonus
/// to attribute-derived terms. Flat formula terms remain unchanged.
DLL_LINKAGE int coefficient(const JsonNode & effect, const CGHeroInstance & hero,
	int divineMandateEfficiencyBonusPercent);
DLL_LINKAGE int efficiencyPercent(const CGHeroInstance & hero);
/// True when the hero currently has the active Expert Command Double Command perk.
DLL_LINKAGE bool hasDoubleCommand(const CGHeroInstance * hero);
/// True when the hero currently has the active Basic Command Battle Plan perk.
DLL_LINKAGE bool hasBattlePlan(const CGHeroInstance * hero);
}
