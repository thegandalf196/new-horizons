/*
 * PacksForClientBattle.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../tournament/Tournament.h"
#include "../bonuses/BonusSerializationContext.h"

#include "../battle/NewHorizonsAerialSupremacy.h"
#include <algorithm>
#include <limits>
#include <optional>
#include <set>
#include <vector>

#include "NetPacksBase.h"
#include "SetElementalAttunementState.h"
#include "BattleChanges.h"
#include "BattleUnitStateCompatibility.h"
#include "PacksForClient.h"
#include "../battle/BattleAction.h"
#include "../battle/resistance/DamageKind.h"
#include "../battle/BattleDisplacementCause.h"
#include "../battle/AdverseCombatRerollState.h"
#include "../battle/MoraleSuppressionState.h"
#include "../battle/ReducedExtraActivationState.h"
#include "../battle/CartEffectState.h"
#include "../battle/BattleStalemate.h"
class IBattleInfo;
#include "../battle/NewHorizonsBattlecraft.h"
#include "../battle/NewHorizonsElementalRebirth.h"
#include "../battle/BattleInfo.h"
#include "../spells/AutomaticHeroCast.h"
#include "../spells/NewHorizonsCrossSchoolFormula.h"
#include "../battle/BattleDeploymentState.h"
#include "../battle/BattleHexArray.h"
#include "../battle/BattleUnitTurnReason.h"
#include "../filesystem/ResourcePath.h"
#include "../mapObjects/army/CStackBasicDescriptor.h"
#include "../entities/hero/NewHorizonsNecromancy.h"
#include "../texts/MetaString.h"

class CClient;

class CGHeroInstance;
class CArmedInstance;
class IBattleState;
class BattleInfo;

struct DLL_LINKAGE BattleStart : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	std::unique_ptr<BattleInfo> info;
	newHorizonsTraining::Batch trainingEntry;
	bool trainingReplay = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && info)
			info->si.validateSerialization();
		if(h.saving && info)
			info->validateOwnedBonusSerialization(BonusSerializationContext::fromHandler(h));
		if(h.saving && info) info->validateSylvanTacticsSerialization(h);
		if(h.saving && info)
			info->validatePassiveFactionStateSerialization();
		if(h.saving && info)
			info->validateCapturedSideSpecialtiesSerialization(h);
		if(h.saving && info)
			newHorizonsMagic::validateCanonicalSpellClausesSerialization(info->getMagicRules(),
				true,
				true);
		if(h.saving && info)
			newHorizonsMagic::validateTravelDayEndSerialization(info->getMagicRules(),
				true,
				true);
		if(h.saving && info)
			info->validateProtectedAdventureMobilitySerialization();
		if(h.saving && trainingReplay && (!info || info->trainingEntrySnapshot.empty()
			|| !trainingEntry.empty()))
			throw std::runtime_error("Invalid training replay snapshot");
		if(h.saving)
			trainingEntry.validateSerialization(h);
		if(h.saving && info)
			info->validateRapidResponseSerialization(h);
		if(h.saving && info)
			info->validateTrainingSerialization(h);
		if(h.saving && info) info->validatePlagueSerialization(h);
		if(h.saving && info)
			info->validateSharedPurposeSerialization(h);
		if(h.saving && info)
			info->validateSeizeInitiativeSerialization(h);
		if(h.saving && info)
			info->validateCrisisCommandSerialization(h);
		if(h.saving && info)
			info->validateSwiftRebirthSerialization(h);
		if(h.saving && info)
			info->validateRoyalStandardSerialization(h);
		if(h.saving && info) info->validatePetrifyingBloodSerialization(h);
		if(h.saving && info) info->validateTimedSummonSerialization();
		if(h.saving && info) info->validateParalyzingGazeSerialization(h);
		if(h.saving && info) info->validateAerialSupremacySerialization(h);
		if(h.saving && info)
			info->validateDreadCavalryStateSerialization();
		if(h.saving && info) info->validateSerpentsEmbraceSerialization(h);
		if(h.saving && info)
			info->validateFrozenSerialization(h);
		if(h.saving && info)
			info->validateMoraleActivationSerialization(h);
		if(h.saving && info)
			info->validateHeroicSpiritSerialization(h);
		if(h.saving && info)
			info->validatePerfectFortuneSerialization(h);
		if(h.saving && info)
			info->validateLuckSerendipitySerialization(h);
		if(h.saving && info)
			info->validateDefiantSerialization(h);
		if(h.saving && info)
		{
			info->validateConfusionStates();
		}
		if(h.saving && info)
		{
			info->validateSpellResponseStates();
			info->validateCrossSchoolFormulaSerialization();
		}
		if(h.saving && info)
		{
			info->validateOverwhelmingFormulaStates();
		}
		if(h.saving && info && info->hasBattlecraftMasteryMarkers())
			throw std::runtime_error("Binary BattleStart descriptors cannot preserve active Battlefield Mastery unit markers");
		if(h.saving && info && info->hasCasualtyProvenanceState())
			throw std::runtime_error("Binary BattleStart descriptors cannot preserve casualty health provenance");
		if(h.saving && info)
			info->validateOpportunistSerialization(h);
		if(h.saving && info)
			info->validateNoQuarterLifetimeSerialization();
		if(h.saving && info)
			info->validateVeteranDamageHistorySerialization();
		if(h.saving && info && info->hasArmorerLastStandTransientUnitState())
			throw std::runtime_error("Binary BattleStart cannot preserve active Last Stand unit state");
		if(h.saving && info)
			info->validateExtendSpellSerialization();
		h & battleID;
		h & info;
		if(!h.saving && info)
			info->validateCapturedGamblerPolicy();
		if(!h.saving && info) info->validateMoraleActivationSerialization(h);
		if(!h.saving && info)
			newHorizonsMagic::validateCanonicalSpellClausesSerialization(info->getMagicRules(),
				true,
				true);
		h & trainingEntry;
		h & trainingReplay;
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleNextRound : public CPackForClient
{
	BattleID battleID = BattleID::NONE;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		assert(battleID != BattleID::NONE);
	}
};

/// Publishes the authoritative completion of one independent deployment phase.
struct DLL_LINKAGE BattleDeploymentPhaseChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleDeploymentState state;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && (battleID == BattleID::NONE || !state.independent))
			throw std::runtime_error("Invalid independent deployment phase update");
		if(h.saving)
			state.validateShape();
		h & battleID;
		h & state;
		if(battleID == BattleID::NONE || !state.independent)
			throw std::runtime_error("Invalid independent deployment phase update");
		state.validateShape();
	}
};

/// Replicates the complete authoritative Demonic Reserve battle snapshot after
/// server-side changes that are not fully represented by StartAction.
struct DLL_LINKAGE BattleDemonicGatingStateChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	std::map<CreatureID, TQuantity> reserve;
	std::vector<SideInBattle::PendingDemonicGate> pending;
	std::vector<SideInBattle::GatedDemonicStack> gated;
	bool chainGateArmed = false;
	bool masterGateUsed = false;
	std::optional<uint32_t> masterGateContinuationUnitId;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			for(const auto & gate : pending) gate.validate();
			for(const auto & stack : gated) stack.validate();
		}
		h & battleID;
		h & side;
		h & reserve;
		h & pending;
		h & gated;
		h & chainGateArmed;
		h & masterGateUsed;
		h & masterGateContinuationUnitId;
	}
};

/// Replicates one authorized consumption of a side's adverse combat reroll.
/// The perk is enabled in the battle snapshot; this pack can only mark its
/// single available allowance as used.
struct DLL_LINKAGE BattleAdverseRerollStateChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	AdverseCombatRerollState state;

	void visitTyped(ICPackVisitor & visitor) override;

	void validateShape() const
	{
		if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
			|| !state.enabled || !state.used)
			throw std::runtime_error("Invalid adverse combat reroll state update");
	}

	void validateTransitionFrom(const AdverseCombatRerollState & previous) const
	{
		validateShape();
		// validateShape guarantees an enabled, spent snapshot. The only valid
		// prior state is enabled: either the first consumption advances unused to
		// used, or a replay repeats the already-used snapshot idempotently.
		if(!previous.enabled)
			throw std::runtime_error("Adverse combat reroll update enables or resets its allowance");
	}

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & side;
		h & state;
		validateShape();
	}
};

/// Replicates one authorized cancellation of a side's first negative Morale trigger.
/// The perk is enabled in the battle snapshot; this pack can only mark its allowance as used.
struct DLL_LINKAGE BattleMoraleSuppressionStateChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	MoraleSuppressionState state;

	void visitTyped(ICPackVisitor & visitor) override;

	void validateShape() const
	{
		if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
			|| (!state.used && !state.roundUsed))
			throw std::runtime_error("Invalid Morale suppression state update");
		state.validate();
	}

	void validateTransitionFrom(const MoraleSuppressionState & previous) const
	{
		validateShape();
		previous.validate();
		// Replayed spent snapshots are harmless; any new update must equal the
		// exact result of one negative trigger, which spends round Unbreakable
		// before battle-long Rally and cannot enable or reset either allowance.
		if(state == previous)
			return;

		auto expected = previous;
		expected.consume(true);
		if(state != expected)
			throw std::runtime_error("Morale suppression update is not a legal single-trigger transition");
	}

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & side;
		h & state;
		validateShape();
	}
};

/// Compare-and-apply a captured queue transition, never a request for a new activation.
struct DLL_LINKAGE BattleRapidResponseStateChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	RapidResponseState expected;
	RapidResponseState state;
	enum class Transition : uint8_t { CAPTURE, CONSUME, CLEAR };
	Transition transition = Transition::CAPTURE;
	void visitTyped(ICPackVisitor & visitor) override;
	void validateAgainst(const CBattleInfoCallback & battle) const;
	template <typename Handler> void serialize(Handler & h)
	{
		expected.validateShape();
		state.validateShape();
		if((h.saving && (battleID == BattleID::NONE
				|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
				|| transition > Transition::CLEAR)))
			throw std::runtime_error("Invalid or unsupported Rapid Response update");
		h & battleID;
		h & side;
		h & expected;
		h & state;
		h & transition;
		if(!h.saving)
		{
			expected.validateShape();
			state.validateShape();
			if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
				|| transition > Transition::CLEAR)
				throw std::runtime_error("Invalid saved Rapid Response update");
		}
	}
};

/// Replicates accepted Cart allowances without attaching them to a mortal unit.
struct DLL_LINKAGE BattleCartEffectStateChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	newHorizonsCartEffects::State state;
	void visitTyped(ICPackVisitor & visitor) override;
	void validateAgainst(const IBattleInfo & battle) const;
	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID & side & state;
	}
};

/// Replicates the authority's battle stalemate window for the round limit.
struct DLL_LINKAGE BattleStalemateStateChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	battleStalemate::State state;
	void visitTyped(ICPackVisitor & visitor) override;
	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID & state;
	}
};

/// Replicates Quartermaster's once-per-combat expenditure and active reduced-output identity.
struct DLL_LINKAGE BattleReducedExtraActivationStateChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	ReducedExtraActivationState state;

	void visitTyped(ICPackVisitor & visitor) override;

	void validateShape() const
	{
		if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER))
			throw std::runtime_error("Invalid reduced extra activation state update");
		state.validateShape();
	}

	void validateTransitionFrom(const ReducedExtraActivationState & previous) const
	{
		validateShape();
		state.validateTransitionFrom(previous);
	}

	template <typename Handler>
	void serialize(Handler & h)
	{
		h & battleID;
		h & side;
		h & state;
		validateShape();
	}
};

/// Consumes one cause-specific exemption after validating the actual enemy denial.
struct DLL_LINKAGE SetArmorerDefiantState : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	uint32_t attackerId = std::numeric_limits<uint32_t>::max();
	uint32_t targetId = std::numeric_limits<uint32_t>::max();
	newHorizonsArmorer::DefiantDenialCause cause = newHorizonsArmorer::DefiantDenialCause::INNATE_BLOCK;
	ArmorerDefiantState state;
	std::optional<newHorizonsAerialSupremacy::Excursion> aerialExcursion;

	void visitTyped(ICPackVisitor & visitor) override;
	void validateAgainst(const CBattleInfoCallback & battle) const;
	void validateShape() const
	{
		using Cause = newHorizonsArmorer::DefiantDenialCause;
		if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
			|| attackerId == std::numeric_limits<uint32_t>::max() || targetId == std::numeric_limits<uint32_t>::max()
			|| attackerId == targetId || state.lastConsumedRound < 0
			|| (cause != Cause::INNATE_BLOCK && cause != Cause::NO_QUARTER && cause != Cause::EXPERT_SHROUD
				&& cause != Cause::PARALYZING_GAZE))
			throw std::runtime_error("Invalid Defiant consumption packet");
		state.validate();
		if(aerialExcursion)
		{
			aerialExcursion->validateShape();
			if(cause != Cause::PARALYZING_GAZE || aerialExcursion->actor != targetId
				|| aerialExcursion->opponent != attackerId)
				throw std::runtime_error("Invalid aerial Defiant opportunity");
		}
	}
	void validateTransitionFrom(const ArmorerDefiantState & previous, int32_t currentRound) const
	{
		validateShape();
		previous.validate();
		auto expected = previous;
		if(!expected.consumeAt(currentRound) || expected != state)
			throw std::runtime_error("Defiant packet is not a first current-round consumption");
	}
	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateShape();
		}
		h & battleID;
		h & side;
		h & attackerId;
		h & targetId;
		h & cause;
		h & state;
		h & aerialExcursion;
		validateShape();
	}
};

/// Replicates a side's bounded response window after an accepted enemy spell or
/// consumes it after that side accepts a hero spell.
/// Published only after an accepted enemy Hero spell changed captured recipients.

struct DLL_LINKAGE SetSpellResponseState : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	SpellResponseState state;

	void visitTyped(ICPackVisitor & visitor) override;

	void validateShape() const
	{
		if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER))
			throw std::runtime_error("Invalid Spell Response state update target");
		state.validate();
	}

	void validateTransitionFrom(const SpellResponseState & previous, int32_t currentRound) const
	{
		validateShape();
		if(state == previous)
			return;
		if(state.hasState())
		{
			if(state.armedInRound != currentRound)
				throw std::runtime_error("Spell Response state can only be armed in the current round");
			return;
		}
		auto expected = previous;
		if(!expected.consumeAt(currentRound) || state != expected)
			throw std::runtime_error("Spell Response state update is not a legal consumption");
	}

	template <typename Handler>
	void serialize(Handler & h)
	{
		if(h.saving)
			validateShape();
		h & battleID;
		h & side;
		h & state;
		validateShape();
	}
};

/// Registers an eligible accepted cast or claims the first actual qualifying
/// injury. Tokens are never rewound or reassigned during a combat.
struct DLL_LINKAGE SetOverwhelmingFormulaState : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	OverwhelmingFormulaState state;

	void visitTyped(ICPackVisitor & visitor) override;

	void validateShape() const
	{
		if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER))
			throw std::runtime_error("Invalid Overwhelming Formula state update target");
		state.validateShape();
	}

	void validateTransitionFrom(const OverwhelmingFormulaState & previous) const
	{
		validateShape();
		previous.validateShape();
		if(state == previous)
			return;
		if(previous.lastCandidateCastToken != std::numeric_limits<OverwhelmingFormulaState::CastToken>::max()
			&& state.lastCandidateCastToken == previous.lastCandidateCastToken + 1
			&& state.winningCastToken == previous.winningCastToken)
			return;
		if(state.lastCandidateCastToken == previous.lastCandidateCastToken
			&& previous.winningCastToken == OverwhelmingFormulaState::INVALID_CAST_TOKEN
			&& state.winningCastToken != OverwhelmingFormulaState::INVALID_CAST_TOKEN)
			return;
		throw std::runtime_error("Invalid Overwhelming Formula state transition");
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			validateShape();
		h & battleID;
		h & side;
		h & state;
		validateShape();
	}
};

/// Replicates the first eligible accepted Wait/Defend action of a side's round.
struct DLL_LINKAGE SetBattlecraftMasteryAward : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	uint32_t unitId = std::numeric_limits<uint32_t>::max();
	int32_t round = -1;
	BattlecraftMasteryAction action = BattlecraftMasteryAction::WAIT;

	void visitTyped(ICPackVisitor & visitor) override;

	void validateShape() const
	{
		if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
			|| unitId == std::numeric_limits<uint32_t>::max() || round < 1
			|| (action != BattlecraftMasteryAction::WAIT && action != BattlecraftMasteryAction::DEFEND))
			throw std::runtime_error("Invalid Battlefield Mastery award update");
	}

	void validateTransitionFrom(int32_t previousAwardRound, int32_t currentRound) const
	{
		validateShape();
		if(round != currentRound || previousAwardRound >= currentRound)
			throw std::runtime_error("Battlefield Mastery award is not the first action in the current round");
	}

	template <typename Handler>
	void serialize(Handler & h)
	{
		if(h.saving)
			validateShape();
		h & battleID;
		h & side;
		h & unitId;
		h & round;
		h & action;
		validateShape();
	}
};

/// Authority-authored suspension/return receipt and its exact dedicated grant.
struct DLL_LINKAGE BattleCrisisCommandChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	newHorizonsCrisisCommand::State state;
	BattleSide allowanceSide = BattleSide::NONE;
	std::optional<HeroActionAllowanceState> allowances;
	void visitTyped(ICPackVisitor & visitor) override;
	void validateShape() const
	{
		if(battleID == BattleID::NONE || (allowances.has_value()
			!= (allowanceSide == BattleSide::ATTACKER || allowanceSide == BattleSide::DEFENDER))
			|| (!allowances && allowanceSide != BattleSide::NONE))
			throw std::runtime_error("Invalid Crisis Command packet");
		state.validateShape();
		if(allowances) allowances->validateShape();
	}
	template<typename Handler> void serialize(Handler & h)
	{
		if(h.saving) validateShape();
		if(h.saving) state.validatePhysicalCureSerialization(h);
		h & battleID; h & state; h & allowanceSide; h & allowances;
		validateShape();
	}
};

struct DLL_LINKAGE BattleSetActiveStack : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	uint32_t stack = 0;
	BattleUnitTurnReason reason = BattleUnitTurnReason::TURN_QUEUE;
	bool preparingActivation = false;
	int32_t readyActivationSerial = -1;

	void validateInputReadiness() const
	{
		const bool ready = reason == BattleUnitTurnReason::ACTIVATION_READY;
		if((ready && (preparingActivation || readyActivationSerial < 0))
			|| (!ready && readyActivationSerial != -1)
			|| (preparingActivation && (reason == BattleUnitTurnReason::AUTOMATIC_ACTION
				|| reason == BattleUnitTurnReason::CRISIS_RESUME)))
			throw std::runtime_error("Invalid activation input readiness packet");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			validateInputReadiness();
		h & battleID;
		h & stack;
		h & reason;
		h & preparingActivation;
		h & readyActivationSerial;
		validateInputReadiness();
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleCancelled: public CPackForClient
{
	BattleID battleID = BattleID::NONE;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		assert(battleID != BattleID::NONE);
	}
};

/// Ends a scheduled fight of Tournament mode: the battle goes, both heroes are again as they were that morning,
/// and the match records the result. Takes the place of BattleResultAccepted, BattleResultsApplied and BattleEnded.
struct DLL_LINKAGE TournamentFightEnded : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	tournament::Attempt attempt;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & attempt;
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleResultAccepted : public CPackForClient
{
	struct HeroBattleResults
	{
		ObjectInstanceID heroID;
		ObjectInstanceID armyID;
		TExpType exp = 0;

		template <typename Handler> void serialize(Handler & h)
		{
			h & heroID;
			h & armyID;
			h & exp;
		}
	};

	BattleID battleID = BattleID::NONE;
	BattleSideArray<HeroBattleResults> heroResult;
	BattleSide winnerSide;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & heroResult;
		h & winnerSide;
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleResult : public Query
{
	BattleID battleID = BattleID::NONE;
	EBattleResult result = EBattleResult::NORMAL;
	BattleSide winner = BattleSide::NONE; //0 - attacker, 1 - defender, 2 - draw
	PlayerColor attacker; //used in case of a draw
	BattleSideArray<std::map<CreatureID, si32>> casualties; //first => casualties of attackers - map crid => number
	BattleSideArray<TExpType> exp{0,0}; //exp for attacker and defender
	BattleSideArray<std::map<CreatureID, si32>> necromancyEligibleCasualties;
	bool necromancyEligibilityCaptured = false;
	BattleSideArray<std::map<CreatureID, si32>> necromancyNonlivingEligibleCasualties;
	BattleSideArray<std::map<CreatureID, si32>> necromancyUndeadEligibleCasualties;
	bool necromancySpecialEligibilityCaptured = false;
	/// Snapshot from the original losing-army roster, captured before casualties are applied.
	bool necromancyDefeatedArmyHadLivingChampion = false;

	bool hasSpecialNecromancyCasualties() const
	{
		return necromancySpecialEligibilityCaptured
			|| !necromancyNonlivingEligibleCasualties[BattleSide::ATTACKER].empty()
			|| !necromancyNonlivingEligibleCasualties[BattleSide::DEFENDER].empty()
			|| !necromancyUndeadEligibleCasualties[BattleSide::ATTACKER].empty()
			|| !necromancyUndeadEligibleCasualties[BattleSide::DEFENDER].empty();
	}

	bool isSpecialNecromancyCaptureValid() const
	{
		if(!necromancySpecialEligibilityCaptured && hasSpecialNecromancyCasualties())
			return false;
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		{
			for(const auto & entry : necromancyNonlivingEligibleCasualties[side])
			{
				if(!entry.first.hasValue() || entry.second < 0)
					return false;
			}
			for(const auto & entry : necromancyUndeadEligibleCasualties[side])
			{
				if(!entry.first.hasValue() || entry.second < 0)
					return false;
			}
		}
		return true;
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && !isSpecialNecromancyCaptureValid())
			throw std::runtime_error("Invalid Necromancy special casualty capture");
		h & battleID;
		h & queryID;
		h & result;
		h & winner;
		h & casualties;
		h & exp;
		h & necromancyEligibleCasualties;
		h & necromancyEligibilityCaptured;
		h & necromancyNonlivingEligibleCasualties;
		h & necromancyUndeadEligibleCasualties;
		h & necromancySpecialEligibilityCaptured;
		h & necromancyDefeatedArmyHadLivingChampion;
		if(!isSpecialNecromancyCaptureValid())
			throw std::runtime_error("Invalid Necromancy special casualty capture");
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleLogMessage : public CPackForClient, public scripting::ApiSharedPointer<BattleLogMessage>
{
	BattleID battleID = BattleID::NONE;
	std::vector<MetaString> lines;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & lines;
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleStackMoved : public CPackForClient, public scripting::ApiSharedPointer<BattleStackMoved>
{
	BattleID battleID = BattleID::NONE;
	ui32 stack = 0;
	BattleHexArray tilesToMove;
	int distance = 0;
	bool teleporting = false;
	BattleDisplacementCause displacementCause = BattleDisplacementCause::NONE;
	
	void validateDisplacementShape() const
	{
		if(!validBattleDisplacementCause(displacementCause))
			throw std::runtime_error("Unknown forced displacement cause");
		if(displacementCause != BattleDisplacementCause::NONE
			&& (battleID == BattleID::NONE || tilesToMove.size() != 1 || distance != 0))
			throw std::runtime_error("Forced displacement requires one endpoint and no walking distance");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateDisplacementShape();
		}
		h & battleID;
		h & stack;
		h & tilesToMove;
		h & distance;
		h & teleporting;
		h & displacementCause;
		if(!h.saving)
			validateDisplacementShape();
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleUnitsChanged : public CPackForClient, public scripting::ApiSharedPointer<BattleUnitsChanged>
{
	BattleID battleID = BattleID::NONE;
	std::vector<UnitChanges> changedStacks;
	std::optional<newHorizonsElementalRebirth::ChainConsumption> rebirthChainConsumption;
	std::optional<newHorizonsElementalRebirth::PhoenixSparkConsumption> phoenixSparkConsumption;

	void validatePhoenixSparkShape() const
	{
		if(!phoenixSparkConsumption)
			return;
		phoenixSparkConsumption->validateShape();
		if(battleID == BattleID::NONE || !changedStacks.empty() || rebirthChainConsumption)
			throw std::runtime_error("Phoenix Spark receipt must precede its separate summon operation");
	}

	void validateRebirthChainShape() const
	{
		if(!rebirthChainConsumption)
			return;
		rebirthChainConsumption->validateShape();
		const auto expectedOperation = rebirthChainConsumption->rollback
			? UnitChanges::EOperation::REMOVE : UnitChanges::EOperation::ADD;
		if(battleID == BattleID::NONE || changedStacks.size() != 1
			|| changedStacks.front().operation != expectedOperation
			|| changedStacks.front().id != rebirthChainConsumption->spawnUnitId)
			throw std::runtime_error("Rebirth Chain provenance must accompany exactly its output operation");
		if(rebirthChainConsumption->rollback)
			return;
		battle::UnitInfo output;
		output.load(changedStacks.front().id, changedStacks.front().data);
		if(output.side != rebirthChainConsumption->side || !output.summoned || output.natureSummoned
			|| output.count <= 0 || output.phantomIntegrity != 0 || output.phantomDuration != 0
			|| output.rebirthOriginalAggregateHP != 0)
			throw std::runtime_error("Invalid Rebirth Chain output ADD");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void validateSerializationPrefix(Handler & h)
	{
		if(h.saving)
		{
			validateRebirthChainShape();
			validatePhoenixSparkShape();
			for(const auto & change : changedStacks)
			{
				battleUnitStateCompatibility::validateForEnvelope(change, h);
			}
		}

		if(h.saving)
		{
			for(auto & change : changedStacks)
				change.validateSerializationPrefix(h);
		}
	}

	template <typename Handler> void serialize(Handler & h)
	{
		validateSerializationPrefix(h);
		h & battleID;
		h & changedStacks;
		h & rebirthChainConsumption;
		h & phoenixSparkConsumption;
		if(!h.saving)
		{
			validateRebirthChainShape();
			validatePhoenixSparkShape();
		}
		assert(battleID != BattleID::NONE);
	}
};

struct BattleStackAttacked
{
	ui32 stackAttacked = 0, attackerID = 0;
	ui32 killedAmount = 0;
	int64_t damageAmount = 0;
	UnitChanges newState;
	enum EFlags
	{
		KILLED = 1,
		SECONDARY = 2,
		REBIRTH = 4,
		CLONE_KILLED = 8,
		SPELL_EFFECT = 16,
		GUARDIAN_SPIRIT_EXHAUSTED = 32,
		SHATTER = 64,
		SPELL_HIT_EFFECT = 128, // Replay the authored impact on this spell's overflow injury.
	};
	ui32 flags = 0; //uses EFlags (above)
	battle::DamageKind damageKind = battle::DamageKind::UNCLASSIFIED; // Named by the producer; serialized from NEW_HORIZONS_RESISTANCE, UNCLASSIFIED when read from an older format or built by hand.
	SpellID spellID = SpellID::NONE; // Used by SPELL_EFFECT and presentation-only SPELL_HIT_EFFECT.
	BattleSide armorerLastStandSide = BattleSide::NONE;
	bool armorerLastStandEndsActivation = false;

	void validateArmorerLastStandShape() const
	{
		if(armorerLastStandSide != BattleSide::NONE
			&& armorerLastStandSide != BattleSide::ATTACKER
			&& armorerLastStandSide != BattleSide::DEFENDER)
			throw std::runtime_error("Invalid Last Stand attack side");
		const auto & state = newState.data["state"];
		const bool passiveDefend = state["armorerLastStandDefending"].Bool();
		const bool endedActivation = state["armorerLastStandEndedActivation"].Bool();
		if((armorerLastStandSide != BattleSide::NONE
				&& (!passiveDefend || newState.id != stackAttacked
					|| newState.operation != UnitChanges::EOperation::UPDATE))
			|| (armorerLastStandEndsActivation
				&& (armorerLastStandSide == BattleSide::NONE || !endedActivation)))
			throw std::runtime_error("Invalid Last Stand unit state in attack hit");
	}

	bool killed() const//if target stack was killed
	{
		return flags & KILLED || flags & CLONE_KILLED;
	}
	bool cloneKilled() const
	{
		return flags & CLONE_KILLED;
	}
	bool shattered() const
	{
		return flags & SHATTER;
	}
	bool isSecondary() const//if stack was not a primary target (receives no spell effects)
	{
		return flags & SECONDARY;
	}
	///Attacked with spell (SPELL_LIKE_ATTACK)
	bool isSpell() const
	{
		return flags & SPELL_EFFECT;
	}
	bool willRebirth() const//resurrection, e.g. Phoenix
	{
		return flags & REBIRTH;
	}

	template <typename Handler> void validateSerializationPrefix(Handler & h)
	{
		if(h.saving)
		{
			battleUnitStateCompatibility::validateForEnvelope(newState, h);
		}
		if(h.saving)
			validateArmorerLastStandShape();
		if(h.saving)
		{
			newState.validateSerializationPrefix(h);
		}
	}

	template <typename Handler> void serialize(Handler & h)
	{
		validateSerializationPrefix(h);
		h & stackAttacked;
		h & attackerID;
		h & newState;
		h & flags;
		h & killedAmount;
		h & damageAmount;
		h & spellID;
		h & armorerLastStandSide;
		h & armorerLastStandEndsActivation;
		validateArmorerLastStandShape();
		battle::serializeDamageKind(h, damageKind);
	}
	bool operator<(const BattleStackAttacked & b) const
	{
		return stackAttacked < b.stackAttacked;
	}
};

struct DLL_LINKAGE BattleAttack : public CPackForClient
{
	/// Accepted-strike presentation facts survive consumption of the last charge.
	bool focusMagicRanged = false;
	bool focusMagicConverted = false;
	/// Authoritative previous hit position for a ranged chain hop; ordinary shots use INVALID.
	BattleHex rangedChainOrigin = BattleHex::INVALID;
	std::optional<newHorizonsAerialSupremacy::Excursion> aerialExcursion;
	BattleUnitsChanged attackerChanges;
	/// Server-authored post-roll snapshot, shared by every target of the strike.
	BattleSide fortuneSide = BattleSide::NONE;
	std::optional<SylvanLuckState> fortuneState;
	BattleSide perfectFortuneSide = BattleSide::NONE;
	std::optional<PerfectFortuneState> perfectFortuneState;
	BattleSide luckSerendipitySide = BattleSide::NONE;
	std::optional<LuckSerendipityState> luckSerendipityState;

	BattleID battleID = BattleID::NONE;
	std::vector<BattleStackAttacked> bsa;
	ui32 stackAttacking = 0;
	ui32 flags = 0; //uses Eflags (below)
	enum EFlags { SHOT = 1, COUNTER = 2, LUCKY = 4, UNLUCKY = 8, BALLISTA_DOUBLE_DMG = 16, DEATH_BLOW = 32, SPELL_LIKE = 64, CUSTOM_ANIMATION = 256, LAST_STAND_RETALIATION = 512};

	BattleHex tile;
	SpellID spellID = SpellID::NONE; //for SPELL_LIKE
	/// Server-authored trigger marker.  The receiver validates the gated-stack
	/// identity and qualifying lethal hit before arming its local token.
	bool chainGateTriggered = false;
	/// Snapshot carried when an eligible primary attack advances the hero-side
	/// Relentless Assault chain. The ordinary activation boundary is replicated
	/// by BattleSetActiveStack and deterministically advances both sides.
	BattleSide relentlessAssaultSide = BattleSide::NONE;
	std::optional<RelentlessAssaultState> relentlessAssaultState;

	bool shot() const//distance attack - decrease number of shots
	{
		return flags & SHOT;
	}
	bool counter() const//is it counterattack?
	{
		return flags & COUNTER;
	}
	bool lucky() const
	{
		return flags & LUCKY;
	}
	bool unlucky() const
	{
		return flags & UNLUCKY;
	}
	bool ballistaDoubleDmg() const //if it's ballista attack and does double dmg
	{
		return flags & BALLISTA_DOUBLE_DMG;
	}
	bool deathBlow() const
	{
		return flags & DEATH_BLOW;
	}
	bool spellLike() const
	{
		return flags & SPELL_LIKE;
	}
	bool playCustomAnimation() const
	{
		return flags & CUSTOM_ANIMATION;
	}
	bool lastStandRetaliation() const
	{
		return flags & LAST_STAND_RETALIATION;
	}
	void validateRangedChainOrigin() const
	{
		if(rangedChainOrigin == BattleHex::INVALID)
			return;
		if(!rangedChainOrigin.isAvailable() || !tile.isAvailable() || rangedChainOrigin == tile
			|| !shot() || counter() || spellLike() || bsa.size() != 1 || bsa.front().isSecondary()
			|| bsa.front().attackerID != stackAttacking || aerialExcursion)
			throw std::runtime_error("Invalid ranged chain origin receipt");
	}
	void validateAerialExcursionMarker() const
	{
		if(!aerialExcursion)
			return;
		aerialExcursion->validateShape();
		if(shot() || !counter() || spellLike() || bsa.empty()
			|| aerialExcursion->actor != stackAttacking || aerialExcursion->target != tile)
			throw std::runtime_error("Aerial Supremacy requires its physical ordinary counter");
	}
	void validateLuckSerendipityMarker() const
	{
		const bool validSide = luckSerendipitySide == BattleSide::ATTACKER || luckSerendipitySide == BattleSide::DEFENDER;
		if(luckSerendipityState.has_value() != validSide
			|| (!luckSerendipityState && luckSerendipitySide != BattleSide::NONE))
			throw std::runtime_error("Invalid Luck Serendipity attack side");
		if(luckSerendipityState)
		{
			luckSerendipityState->validate();
			if(!luckSerendipityState->enabled || luckSerendipityState->round < 1 || bsa.empty())
				throw std::runtime_error("Invalid Luck Serendipity strike snapshot");
		}
	}
	void validatePerfectFortuneMarker() const
	{
		const bool validSide = perfectFortuneSide == BattleSide::ATTACKER || perfectFortuneSide == BattleSide::DEFENDER;
		if(perfectFortuneState.has_value() != validSide
			|| (!perfectFortuneState && perfectFortuneSide != BattleSide::NONE))
			throw std::runtime_error("Invalid Perfect Fortune attack side");
		if(perfectFortuneState)
		{
			perfectFortuneState->validate();
			if(!perfectFortuneState->enabled || !perfectFortuneState->used || !lucky() || unlucky() || bsa.empty())
				throw std::runtime_error("Invalid Perfect Fortune consumed strike snapshot");
		}
	}
	void validateLastStandMarker() const
	{
		const bool endedActiveActivation = std::ranges::any_of(bsa, [](const BattleStackAttacked & hit)
			{ return hit.armorerLastStandEndsActivation; });
		if(lastStandRetaliation() != endedActiveActivation)
			throw std::runtime_error("Last Stand retaliation marker does not match its activation-ending hit");
	}
	void validateFocusMagicMarker() const
	{
		if((focusMagicConverted && !focusMagicRanged)
			|| (focusMagicRanged && (!shot() || bsa.empty())))
			throw std::runtime_error("Invalid Focus Magic attack presentation");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void validateSerializationPrefix(Handler & h)
	{
		if(h.saving)
		{
			validateRangedChainOrigin();
			validateFocusMagicMarker();
		}
		if(h.saving && aerialExcursion)
		{
			validateAerialExcursionMarker();
		}
		if(h.saving)
		{
			validatePerfectFortuneMarker();
			validateLuckSerendipityMarker();
			for(const auto & change : attackerChanges.changedStacks)
			{
				battleUnitStateCompatibility::validateForEnvelope(change, h);
			}
			for(const auto & hit : bsa)
			{
				battleUnitStateCompatibility::validateForEnvelope(hit.newState, h);
			}
		}
		if(h.saving)
			validateLastStandMarker();
		if(h.saving)
		{
			// Match the remaining wire traversal: targets, attacker, strike tails.
			for(auto & hit : bsa)
				hit.validateSerializationPrefix(h);
			attackerChanges.validateSerializationPrefix(h);
			if(fortuneState)
				fortuneState->validateSerializationPrefix(h);
		}
	}

	template <typename Handler> void serialize(Handler & h)
	{
		validateSerializationPrefix(h);
		h & battleID;
		h & bsa;
		h & stackAttacking;
		h & flags;
		h & focusMagicRanged;
		h & focusMagicConverted;
		h & tile;
		h & spellID;
		h & attackerChanges;
		h & fortuneSide;
		h & fortuneState;
		if(fortuneState && fortuneSide != BattleSide::ATTACKER && fortuneSide != BattleSide::DEFENDER)
			throw std::runtime_error("Invalid fortune packet side");
		h & chainGateTriggered;
		if(h.saving && (relentlessAssaultState.has_value()
			!= (relentlessAssaultSide == BattleSide::ATTACKER || relentlessAssaultSide == BattleSide::DEFENDER)))
			throw std::runtime_error("Invalid Relentless Assault attack snapshot");
		h & relentlessAssaultSide;
		h & relentlessAssaultState;
		if(!h.saving && (relentlessAssaultState.has_value()
			!= (relentlessAssaultSide == BattleSide::ATTACKER || relentlessAssaultSide == BattleSide::DEFENDER)))
			throw std::runtime_error("Invalid Relentless Assault attack snapshot");
		h & perfectFortuneSide;
		h & perfectFortuneState;
		h & luckSerendipitySide;
		h & luckSerendipityState;
		if(!h.saving)
		{
			validateFocusMagicMarker();
			validateLastStandMarker();
			validateLuckSerendipityMarker();
			validatePerfectFortuneMarker();
		}
		assert(battleID != BattleID::NONE);
		h & aerialExcursion;
		if(!h.saving)
			validateAerialExcursionMarker();
		h & rangedChainOrigin;
		if(!h.saving)
			validateRangedChainOrigin();
	}
};

struct DLL_LINKAGE StartAction : public CPackForClient
{
	StartAction() = default;
	explicit StartAction(BattleAction act)
		: ba(std::move(act))
	{
	}

	BattleID battleID = BattleID::NONE;
	BattleAction ba;
	std::optional<FocusFireState> focusFire;
	std::optional<HeroOrderState> orderState;
	/// When true, the accepted canonical Order is upserted without replacing
	/// other same-side Orders. Legacy writes cannot represent that intent.
	bool preserveOtherOrders = false;
	/// Server-derived Double Command transition for this accepted Order, when any.
	std::optional<DoubleCommandState> doubleCommandState;
	/// Server-derived Battle Plan completion for its accepted opening Order.
	std::optional<PreCombatOrderState> preCombatOrderState;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(orderState)
			orderState->validateHeroLuckSerialization(h);
		if(orderState)
			orderState->validateRoyalStandardSerialization(h);
		if(h.saving && !ba.spellCurePhysicalAffliction.empty())
			ba.validatePhysicalCureSerialization();
		h & battleID;
		h & ba;
		h & focusFire;
		h & orderState;
		h & preserveOtherOrders;
		h & doubleCommandState;
		h & preCombatOrderState;
		assert(battleID != BattleID::NONE);
	}
};

/// Purify's selected removals complete after its ordinary accepted cast packet.
/// This fills only the first leg of that exact still-pending Divine Mandate pair.
struct DLL_LINKAGE BattleDivineMandateRecipientsChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	uint32_t pendingGrantId = 0;
	HeroActionAllowanceState::Receipt originalAction;
	std::vector<uint32_t> recipients;

	void validateShape() const
	{
		using Ledger = HeroActionAllowanceState;
		if(battleID == BattleID::NONE || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
			|| pendingGrantId == 0 || originalAction.grantId == 0 || originalAction.grantId >= pendingGrantId
			|| originalAction.action != Ledger::ActionKind::SPELL || originalAction.allowance != Ledger::AllowanceKind::HERO
			|| originalAction.source != Ledger::GrantSource::ROUND || originalAction.round < 0
			|| !originalAction.divineMandateRecipients.empty() || recipients.empty()
			|| !std::is_sorted(recipients.begin(), recipients.end())
			|| std::adjacent_find(recipients.begin(), recipients.end()) != recipients.end()
			|| std::find(recipients.begin(), recipients.end(), HeroOrderState::INVALID_UNIT_ID) != recipients.end())
			throw std::runtime_error("Invalid completed Divine Mandate recipient capture");
	}
	void visitTyped(ICPackVisitor & visitor) override;
	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			validateShape();
		h & battleID;
		h & side;
		h & pendingGrantId;
		h & originalAction.grantId;
		h & originalAction.action;
		h & originalAction.allowance;
		h & originalAction.source;
		h & originalAction.round;
		h & recipients;
		if(!h.saving)
		{
			originalAction.divineMandateRecipients.clear();
			validateShape();
		}
	}
};

/// Authoritative replacement for a side's transient canonical Order state.
/// Trigger consumption is server-owned; this packet lets every battle snapshot
/// converge after Charge, Protect, Flank, and Second Wind transitions without
/// smuggling state changes through client presentation effects.
struct DLL_LINKAGE BattleHeroOrderStateChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	BattleSide side = BattleSide::NONE;
	/// Legacy projection of the most recently issued Order.
	std::optional<HeroOrderState> state;
	/// Authoritative full same-side Order collection in the multiple-Order format.
	std::optional<std::vector<HeroOrderState>> states;
	/// Authoritative Double Command phase transition, if this update changes it.
	std::optional<DoubleCommandState> doubleCommandState;
	/// Authoritative Battle Plan opening phase transition, if this update changes it.
	std::optional<PreCombatOrderState> preCombatOrderState;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(state)
			state->validateRoyalStandardSerialization(h);
		if(states)
			for(const auto & order : *states)
				order.validateRoyalStandardSerialization(h);
		if(h.saving && preCombatOrderState)
			preCombatOrderState->validateShape();
		if(h.saving)
		{
			if(states)
			{
				std::set<HeroCommand> commands;
				for(const auto & order : *states)
				{
					order.validateShape();
					if(!heroCommands::isActive(order.command) || !commands.insert(order.command).second)
						throw std::runtime_error("Invalid or duplicate Order in battle state update");
				}
				const auto projection = states->empty()
					? std::optional<HeroOrderState>() : std::optional<HeroOrderState>(states->back());
				if(state != projection)
					throw std::runtime_error("Legacy Hero Order state is not the latest collection projection");
			}
			else {
				throw std::runtime_error("Missing full Hero Order collection in a multi-Order state update");
			}
		}
		h & battleID;
		h & side;
		h & state;
		h & states;
		if(!h.saving)
		{
			if(!states)
				throw std::runtime_error("Missing full Hero Order collection in a multi-Order state update");
			std::set<HeroCommand> commands;
			for(const auto & order : *states)
			{
				order.validateShape();
				if(!heroCommands::isActive(order.command) || !commands.insert(order.command).second)
					throw std::runtime_error("Invalid or duplicate Order in battle state update");
			}
			const auto projection = states->empty()
				? std::optional<HeroOrderState>() : std::optional<HeroOrderState>(states->back());
			if(state != projection)
				throw std::runtime_error("Legacy Hero Order state is not the latest collection projection");
		}
		h & doubleCommandState;
		h & preCombatOrderState;
		assert(battleID != BattleID::NONE);
		assert(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER);
	}
};

/// Compare/apply a genuine completed activation; normal-slot provenance is
/// independent of moved flags subsequently reset by earned extra activations.
struct DLL_LINKAGE BattleNormalActivationCompleted : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	uint32_t unitId = SeizeInitiativeState::NO_UNIT;
	SeizeInitiativeState expected;
	void visitTyped(ICPackVisitor & visitor) override;
	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			expected.validateShape();
			if(!expected.enabled() || expected.active != unitId || unitId == SeizeInitiativeState::NO_UNIT)
				throw std::runtime_error("Invalid normal activation completion receipt");
		}
		h & battleID; h & unitId; h & expected;
		if(!h.saving && (!expected.enabled() || expected.active != unitId || unitId == SeizeInitiativeState::NO_UNIT))
			throw std::runtime_error("Invalid normal activation completion receipt");
	}
};

struct DLL_LINKAGE EndAction : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	BattleID battleID = BattleID::NONE;
	bool endsFortuneActivation = false;
	int32_t completedUnitAction = -1;

	template <typename Handler> void serialize(Handler & h)
	{
		if(completedUnitAction < -1)
			throw std::runtime_error("Cannot encode completed creature action receipt");
		h & battleID;
		h & completedUnitAction;
		if(completedUnitAction < -1) throw std::runtime_error("Invalid completed creature action receipt");
		h & endsFortuneActivation;
	}
};

struct DLL_LINKAGE BattleSpellCast : public CPackForClient
{
	bool strongWyvernPoison = false; // Accepted native caster provenance for the red poison visual.
	void validateStrongWyvernPoison() const
	{
		if(strongWyvernPoison && (spellID != SpellID::POISON || castByHero || casterStack < 0 || activeCast
			|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)))
			throw std::runtime_error("Invalid stronger Wyvern Poison visual receipt");
	}
	spells::AutomaticHeroCastReceipt automaticHeroCast;
	void validateAutomaticHeroCast() const
	{
		automaticHeroCast.validateEnvelope(castByHero, activeCast, casterStack, side, paidHeroManaCost);
		if(automaticHeroCast.automatic() && temporalFieldCast)
			throw std::runtime_error("Automatic hero spell cannot carry additional-action metadata");
	}
	std::optional<newHorizonsHeroLuck::Receipt> heroLuck;
	void validateHeroLuckReceipt() const
	{
		if(!heroLuck)
			return;
		heroLuck->validate();
		if(!activeCast || !castByHero || casterStack >= 0
			|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
			|| (heroLuck->procFlags & ~uint8_t{6}) != 0)
			throw std::runtime_error("Invalid hero spell Luck receipt envelope");
	}
	BattleID battleID = BattleID::NONE;
	bool activeCast = true;
	BattleSide side = BattleSide::NONE; //which hero did cast spell
	SpellID spellID; //id of spell
	ui8 manaGained = 0; //mana channeling ability
	BattleHex tile; //destination tile (may not be set in some global/mass spells
	std::vector<ui32> affectedCres; //ids of creatures affected by this spell, in effect order (e.g. chain-lightning hop order); generally used if spell does not set any effect (like dispel or cure)
	std::set<ui32> resistedCres; // creatures that resisted the spell (e.g. Dwarves)
	std::set<ui32> reflectedCres; // creatures that reflected the spell (e.g. Magic Mirror spell)
	si32 casterStack = -1; // -1 if not cated by creature, >=0 caster stack ID
	bool castByHero = true; //if true - spell has been cast by hero, otherwise by a creature
	bool temporalFieldCast = false; // consumes the saved once-per-combat Sorcery Mass Slow budget
	bool extendedSpell = false;
	std::optional<newHorizonsCrossSchoolFormula::Receipt> crossSchoolFormula;
	int32_t paidHeroManaCost = 0; // gross cost paid by the hero for this accepted cast

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateStrongWyvernPoison();
		}
		if(h.saving)
		{
			validateAutomaticHeroCast();
			validateHeroLuckReceipt();
		}
		if(h.saving && extendedSpell && (!activeCast || !castByHero
			|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)))
			throw std::runtime_error("Invalid Extend Spell cast receipt");
		if(h.saving && crossSchoolFormula)
		{
			crossSchoolFormula->validate();
			if(!activeCast || !castByHero || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
				|| crossSchoolFormula->after.spell != spellID)
				throw std::runtime_error("Invalid or unsupported Cross-School Formula cast receipt");
		}
		h & battleID;
		h & side;
		h & spellID;
		h & manaGained;
		h & tile;
		h & affectedCres;
		h & resistedCres;
		h & reflectedCres;
		h & casterStack;
		h & castByHero;
		h & activeCast;
		h & temporalFieldCast;
		h & paidHeroManaCost;
		if(!h.saving && (paidHeroManaCost < 0
			|| (paidHeroManaCost > 0 && (!castByHero || !activeCast
				|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)))))
			throw std::runtime_error("Invalid accepted hero Mana expenditure metadata");
		h & extendedSpell;
		if(extendedSpell && (!activeCast || !castByHero
			|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)))
			throw std::runtime_error("Invalid Extend Spell cast receipt");
		h & crossSchoolFormula;
		if(!h.saving && crossSchoolFormula)
		{
			crossSchoolFormula->validate();
			if(!activeCast || !castByHero || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
				|| crossSchoolFormula->after.spell != spellID)
				throw std::runtime_error("Invalid saved Cross-School Formula cast receipt");
		}
		h & heroLuck;
		h & automaticHeroCast.kind;
		h & automaticHeroCast.mandateUseOrdinal;
		h & automaticHeroCast.issuingOrder;
		h & automaticHeroCast.issuingRound;
		h & automaticHeroCast.inspiringDuration;
		h & strongWyvernPoison;
		validateStrongWyvernPoison();
		validateAutomaticHeroCast();
		validateHeroLuckReceipt();
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE StacksInjured : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	std::vector<BattleStackAttacked> stacks;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			for(const auto & hit : stacks)
			{
				battleUnitStateCompatibility::validateForEnvelope(hit.newState, h);
			}
		}

		if(h.saving)
		{
			for(auto & hit : stacks)
				hit.validateSerializationPrefix(h);
		}
		h & battleID;
		h & stacks;
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleResultsApplied : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	PlayerColor victor;
	PlayerColor loser;
	ChangeSpells learnedSpells;
	std::vector<BulkMoveArtifacts> movingArtifacts;
	std::vector<GrowUpArtifact> growingArtifacts;
	std::vector<DischargeArtifact> dischargingArtifacts;
	CStackBasicDescriptor raisedStack;
	newHorizonsNecromancy::NecromancyResult necromancy;
	newHorizonsTraining::Batch trainingCompletion;
	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			trainingCompletion.validateSerialization(h);
		if(h.saving)
			necromancy.validateSerialization(h);
		h & battleID;
		h & victor;
		h & loser;
		h & learnedSpells;
		h & movingArtifacts;
		h & growingArtifacts;
		h & dischargingArtifacts;
		h & raisedStack;
		h & trainingCompletion;
		h & necromancy;
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleEnded : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	PlayerColor victor;
	PlayerColor loser;
	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & victor;
		h & loser;
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleObstaclesChanged : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	ObstacleChanges change;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			change.validatePresentationSerialization();
		h & battleID;
		h & change;
		assert(battleID != BattleID::NONE);
	}
};

/// Surviving structural repair only. Neither casualty restoration nor rebuilding.
struct DLL_LINKAGE BattleStructureRepaired : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	EWallPart part = EWallPart::INVALID;
	uint32_t healerID = 0;
	int32_t expectedHP = 0;
	int32_t replacementHP = 0;

	void validateShape() const
	{
		const auto maximum = SiegeInfo::maximumStructuralHP(part);
		if(battleID == BattleID::NONE || maximum <= 0 || expectedHP <= 0
			|| expectedHP >= maximum + SiegeInfo::MAX_GOVERNOR_STRUCTURAL_BONUS
			|| replacementHP <= expectedHP || replacementHP > maximum + SiegeInfo::MAX_GOVERNOR_STRUCTURAL_BONUS)
			throw std::runtime_error("Invalid surviving fortification repair");
	}

	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateShape();
		}
		h & battleID;
		h & part;
		h & healerID;
		h & expectedHP;
		h & replacementHP;
		validateShape();
	}
};

struct DLL_LINKAGE CatapultAttack : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	EWallPart attackedPart = EWallPart::INVALID;
	si16 destinationTile = 0;
	// Legacy hit-quality/animation value (0 = miss, 1 = normal, 2 = critical).
	ui8 damageDealt = 0;
	// Canonical New Horizons ruleset-v3 absolute structural damage. Zero means
	// legacy behavior and preserves the old packet semantics.
	ui16 structuralDamage = 0;
	int32_t killedTowerShooter = -1; //unit ID of tower shooter killed by this attack, or -1 if none
	int attacker = -1; //if -1, then a spell caused this

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & attackedPart;
		h & destinationTile;
		h & damageDealt;
		h & structuralDamage;
		h & killedTowerShooter;
		h & attacker;
		assert(battleID != BattleID::NONE);
	}
};

struct DLL_LINKAGE BattleSetStackProperty : public CPackForClient
{
	enum BattleStackProperty { CASTS, ENCHANTER_COUNTER, UNBIND, CLONED, HAS_CLONE };

	BattleID battleID = BattleID::NONE;
	int stackID = 0;
	BattleStackProperty which = CASTS;
	int val = 0;
	int absolute = 0;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & stackID;
		h & which;
		h & val;
		h & absolute;
		assert(battleID != BattleID::NONE);
	}

protected:
	void visitTyped(ICPackVisitor & visitor) override;
};

///activated at the beginning of turn
struct DLL_LINKAGE BattleTriggerEffect : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	int stackID = 0;
	BonusType effect = BonusType::NONE;
	int val = 0;
	int additionalInfo = 0;
	bool heroicSpiritGrant = false;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && heroicSpiritGrant)
		{
			if(effect != BonusType::MORALE || val <= 0 || stackID < 0 || battleID == BattleID::NONE)
				throw std::runtime_error("Invalid Heroic Spirit grant packet");
		}
		h & battleID;
		h & stackID;
		h & effect;
		h & val;
		h & additionalInfo;
		h & heroicSpiritGrant;
		if(heroicSpiritGrant && (effect != BonusType::MORALE || val <= 0
			|| stackID < 0 || battleID == BattleID::NONE))
			throw std::runtime_error("Invalid Heroic Spirit grant packet");
		assert(battleID != BattleID::NONE);
	}

protected:
	void visitTyped(ICPackVisitor & visitor) override;
};

/// Plays a one-shot animation with an optional sound on the battlefield. Presentation only -
/// changes no game state, so anything that needs a visual for a change it made itself can send it.
struct DLL_LINKAGE BattleAnimationPlayed : public CPackForClient
{
	/// Where one copy of the animation is played. Mirrors battle::Destination - a unit is carried
	/// by id so that playback follows it if it moved since the pack was sent.
	struct DLL_LINKAGE Target
	{
		int32_t unitID = -1;
		BattleHex tile;

		template <typename Handler> void serialize(Handler & h)
		{
			h & unitID;
			h & tile;
		}
	};

	BattleID battleID = BattleID::NONE;
	AnimationPath animation;
	AudioPath sound;
	std::vector<Target> targets;
	float transparency = 1.0f;

	/// Play together with the animations of the next pack instead of on its own, e.g. so that fire
	/// shield flames and the flinch of the burned attacker start on the same frame. Nothing is
	/// played at all unless such a pack follows.
	bool deferred = false;

	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & animation;
		h & sound;
		h & targets;
		h & transparency;
		h & deferred;
		assert(battleID != BattleID::NONE);
	}

protected:
	void visitTyped(ICPackVisitor & visitor) override;
};

struct DLL_LINKAGE BattleUpdateGateState : public CPackForClient
{
	BattleID battleID = BattleID::NONE;
	EGateState state = EGateState::NONE;
	template <typename Handler> void serialize(Handler & h)
	{
		h & battleID;
		h & state;
		assert(battleID != BattleID::NONE);
	}

protected:
	void visitTyped(ICPackVisitor & visitor) override;
};
