/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentRiderState.h"
#include "../json/JsonNode.h"
#include "../serializer/JsonSerializeFormat.h"
#include <limits>
#include <stdexcept>

namespace battle
{
namespace
{
/// A tonic restores at most ten times the HP its strike removes.
constexpr int64_t MAXIMUM_TONIC_BASIS_POINTS = 100000;
}

bool TentRiderState::empty() const noexcept
{
	return tonicBasisPoints == 0 && tonicCapHP == 0 && !tonicArmed;
}

void TentRiderState::beginNormal(bool resumedWait) noexcept
{
	if(!resumedWait)
		tonicArmed = tonicBasisPoints > 0;
}

void TentRiderState::completeNormal(bool waiting) noexcept
{
	if(tonicArmed && !waiting)
		clear();
}

void TentRiderState::endRound() noexcept
{
	if(tonicArmed)
		clear();
}

void TentRiderState::validate() const
{
	if(tonicBasisPoints < 0 || tonicBasisPoints > MAXIMUM_TONIC_BASIS_POINTS || tonicCapHP < 0
		|| (tonicBasisPoints == 0) != (tonicCapHP == 0) || (tonicArmed && tonicBasisPoints == 0))
		throw std::runtime_error("Invalid Tent tonic state");
}

void TentRiderState::serializeJson(JsonSerializeFormat & handler)
{
	handler.serializeInt("tentTonicBP", tonicBasisPoints, 0);
	handler.serializeInt("tentTonicCapHP", tonicCapHP, int64_t{0});
	handler.serializeBool("tentTonicArmed", tonicArmed, false);
	validate();
}

TentRiderState parseTentRiderUnitState(const JsonNode & unit)
{
	TentRiderState parsed;
	const auto & state = unit["state"];
	if(state.isNull())
		return parsed;
	if(!state.isStruct())
		throw std::runtime_error("Tent equipment unit state must be an object");
	const auto integer = [&](const char * key, int64_t maximum) -> int64_t
	{
		const auto & node = state[key];
		if(node.isNull()) return 0;
		if(node.getType() != JsonNode::JsonType::DATA_INTEGER || node.Integer() < 0 || node.Integer() > maximum)
			throw std::runtime_error("Invalid Tent tonic integer state");
		return node.Integer();
	};
	const auto & armed = state["tentTonicArmed"];
	if(!armed.isNull() && !armed.isBool())
		throw std::runtime_error("Invalid Tent tonic activation state");
	parsed.tonicBasisPoints = static_cast<int32_t>(integer("tentTonicBP", MAXIMUM_TONIC_BASIS_POINTS));
	parsed.tonicCapHP = integer("tentTonicCapHP", std::numeric_limits<int64_t>::max());
	parsed.tonicArmed = !armed.isNull() && armed.Bool();
	parsed.validate();
	return parsed;
}

bool hasTentRiderUnitState(const JsonNode & unit)
{
	return !parseTentRiderUnitState(unit).empty();
}
}
