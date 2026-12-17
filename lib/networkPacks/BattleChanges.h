/*
 * BattleChanges.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "../battle/NewHorizonsAerialSupremacy.h"
#include "../battle/DreadCavalryState.h"
#include "../entities/creature/NewHorizonsRecruitmentTraining.h"

#include "../json/JsonNode.h"
#include "../battle/CUnitState.h"
#include "../battle/UnitStateEffectReceipts.h"
#include "../battle/SummonLifetime.h"
#include "../battle/NewHorizonsPlague.h"
#include <limits>

class BattleChanges
{
public:
	enum class EOperation : si8
	{
		ADD,
		UPDATE,
		REMOVE,
	};

	JsonNode data;
	EOperation operation = EOperation::UPDATE;

	BattleChanges() = default;
	explicit BattleChanges(EOperation operation_)
		: operation(operation_)
	{
	}
};

class UnitChanges : public BattleChanges
{
public:
	uint32_t id = 0;
	int64_t healthDelta = 0;

	UnitChanges() = default;
	UnitChanges(uint32_t id_, EOperation operation_)
		: BattleChanges(operation_)
		, id(id_)
	{
	}

	/// Parses each typed receipt the unit state may carry, so malformed data is refused
	/// before it is written or applied.
	void validateReceiptShapes() const
	{
		(void)battle::hasPassiveFactionUnitState(data);
		(void)battle::hasMoraleActivationState(data);
		(void)battle::petrifyingBloodRoundFromJson(data);
		(void)battle::hasVeteranCohesionState(data);
		(void)battle::hasTentRiderUnitState(data);
		(void)battle::hasCartIgnitionUnitState(data);
		(void)battle::hasEternalServitudeState(data);
		(void)battle::hasHeroicSpiritState(data);
		(void)newHorizonsAerialSupremacy::hasRoundState(data);
		(void)battle::hasOverwatchState(data);
		(void)newHorizonsPlague::containsExtendedPropagation(data);
		(void)battle::hasConsecratedUnitState(data);
		(void)battle::hasArcaneWardUnitState(data);
	}

	template <typename Handler> void validateOpportunistSerialization(Handler & h) const
	{
		const auto & marker = data["state"]["luckyOwnAttackSequence"];
		if(!marker.isNull() && !marker.isBool())
			throw std::runtime_error("Own lucky attack sequence must be a boolean");
	}

	template <typename Handler> void validateDreadCavalrySerialization(Handler & h) const
	{
		battle::dreadCavalryStateFromUnitJson(data).validateSerialization(h);
	}

	template <typename Handler> void validateConfusionSerialization(Handler & h) const
	{
		battle::confusionStateFromUnitJson(data).validateSerialization(h);
	}

	template <typename Handler> void validateOverwatchSerialization(Handler & h) const
	{
		battle::forestAmbushStateFromUnitJson(data).validateSerialization(h);
		battle::sylvanAmbushStateFromUnitJson(data).validateSerialization(h);
	}

	template <typename Handler> void validateFrozenSerialization(Handler & h) const
	{
		const auto & state = data["state"];
		if(!state.isStruct() || state.Struct().count("frozenAppliedRound") == 0)
			return;
		const auto & round = state["frozenAppliedRound"];
		if(round.getType() != JsonNode::JsonType::DATA_INTEGER || round.Integer() < -1
			|| round.Integer() > std::numeric_limits<int32_t>::max())
			throw std::runtime_error("Invalid Frozen application receipt in unit update");
	}

	bool hasNoQuarterMoraleState() const
	{
		const auto & remaining = data["state"]["noQuarterMoraleActivationsRemaining"];
		return remaining.isNumber() && remaining.Integer() > 0;
	}

	bool hasCasualtyProvenanceState() const
	{
		return battle::hasCasualtyProvenanceState(data);
	}

	template <typename Handler> void validateTimedSummonSerialization(Handler & h) const
	{
		battle::summonLifetimeFromJson(operation == EOperation::ADD ? data : data["state"]);
	}

	template <typename Handler> void validateSerializationPrefix(Handler & h) const
	{
		if(!h.saving)
			return;
		validateReceiptShapes();
		validateTimedSummonSerialization(h);
		validateFrozenSerialization(h);
		validateOverwatchSerialization(h);
		validateConfusionSerialization(h);
		validateDreadCavalrySerialization(h);
		validateOpportunistSerialization(h);
	}

	template <typename Handler> void serialize(Handler & h)
	{
		validateSerializationPrefix(h);
		h & id;
		h & healthDelta;
		h & data;
		h & operation;
		if(h.saving)
			return;
		validateReceiptShapes();
		validateTimedSummonSerialization(h);
		validateOverwatchSerialization(h);
		validateFrozenSerialization(h);
		validateConfusionSerialization(h);
		validateDreadCavalrySerialization(h);
		validateOpportunistSerialization(h);
	}
};

class ObstacleChanges : public BattleChanges
{
public:
	uint32_t id = 0;

	ObstacleChanges() = default;

	ObstacleChanges(uint32_t id_, EOperation operation_)
		: BattleChanges(operation_),
		id(id_)
	{
	}

	void validatePresentationSerialization() const
	{
		const auto & obstacle = data["obstacle"];
		const auto & flag = obstacle["renderAtEachHex"];
		if(obstacle.isStruct() && obstacle.Struct().contains("renderAtEachHex") && !flag.isBool())
			throw std::runtime_error("Per-hex obstacle presentation must be boolean");
	}
	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			validatePresentationSerialization();
		h & id;
		h & data;
		h & operation;
		if(!h.saving)
			validatePresentationSerialization();
	}
};
