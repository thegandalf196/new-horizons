/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentRiderState.h"
#include "../json/JsonNode.h"
#include "../serializer/JsonSerializeFormat.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace battle
{
bool TentRiderState::empty() const noexcept
{
	return grovePendingHP == 0 && wardRemainingHP == 0 && painReturnBasisPoints == 0
		&& apothecaryBasisPoints == 0 && yurtBasisPoints == 0 && hutReductionBasisPoints == 0
		&& sanctuaryBasisPoints == 0 && !outgoingArmed && !normalActivation
		&& !selectedAttack && primaryTarget == 0;
}

int64_t TentRiderState::beginNormal(bool resumedWait)
{
	if(resumedWait)
	{
		normalActivation = outgoingArmed;
		return 0;
	}
	const auto heal = grovePendingHP;
	grovePendingHP = 0;
	wardRemainingHP = 0;
	painReturnBasisPoints = 0;
	hutReductionBasisPoints = 0;
	sanctuaryBasisPoints = 0;
	outgoingArmed = apothecaryBasisPoints > 0 || yurtBasisPoints > 0;
	normalActivation = outgoingArmed;
	selectedAttack = false;
	primaryTarget = 0;
	return heal;
}

void TentRiderState::completeNormal(bool waiting)
{
	if(!normalActivation || waiting)
		return;
	apothecaryBasisPoints = 0;
	yurtBasisPoints = 0;
	outgoingArmed = false;
	selectedAttack = false;
	primaryTarget = 0;
	normalActivation = false;
}

void TentRiderState::endRound()
{
	apothecaryBasisPoints = 0;
	yurtBasisPoints = 0;
	outgoingArmed = false;
	selectedAttack = false;
	primaryTarget = 0;
	normalActivation = false;
}

int64_t TentRiderState::absorbHostileSpell(int64_t & damage)
{
	const auto absorbed = std::min(std::max<int64_t>(0, damage), wardRemainingHP);
	damage -= absorbed;
	wardRemainingHP -= absorbed;
	return absorbed;
}

void TentRiderState::validate() const
{
	if(grovePendingHP < 0 || wardRemainingHP < 0 || painReturnBasisPoints < 0
		|| apothecaryBasisPoints < 0 || apothecaryBasisPoints > 10000 || yurtBasisPoints < 0
		|| hutReductionBasisPoints < 0 || hutReductionBasisPoints > 10000
		|| sanctuaryBasisPoints < 0 || sanctuaryBasisPoints > 7500
		|| (selectedAttack && !outgoingArmed))
		throw std::runtime_error("Invalid Tent equipment rider state");
}

void TentRiderState::serializeJson(JsonSerializeFormat & handler)
{
	handler.serializeInt("tentGrovePendingHP", grovePendingHP, int64_t{0});
	handler.serializeInt("tentWardRemainingHP", wardRemainingHP, int64_t{0});
	handler.serializeInt("tentPainReturnBP", painReturnBasisPoints, 0);
	handler.serializeInt("tentApothecaryBP", apothecaryBasisPoints, 0);
	handler.serializeInt("tentYurtBP", yurtBasisPoints, 0);
	handler.serializeInt("tentHutReductionBP", hutReductionBasisPoints, 0);
	handler.serializeInt("tentSanctuaryBP", sanctuaryBasisPoints, 0);
	handler.serializeBool("tentOutgoingArmed", outgoingArmed, false);
	handler.serializeBool("tentNormalActivation", normalActivation, false);
	handler.serializeBool("tentSelectedAttack", selectedAttack, false);
	handler.serializeInt("tentPrimaryTarget", primaryTarget, uint32_t{0});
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
			throw std::runtime_error("Invalid Tent equipment integer state");
		return node.Integer();
	};
	const auto boolean = [&](const char * key)
	{
		const auto & node = state[key];
		if(node.isNull()) return false;
		if(!node.isBool())
			throw std::runtime_error("Invalid Tent equipment activation state");
		return node.Bool();
	};
	parsed.grovePendingHP = integer("tentGrovePendingHP", std::numeric_limits<int64_t>::max());
	parsed.wardRemainingHP = integer("tentWardRemainingHP", std::numeric_limits<int64_t>::max());
	parsed.painReturnBasisPoints = static_cast<int32_t>(integer("tentPainReturnBP", std::numeric_limits<int32_t>::max()));
	parsed.apothecaryBasisPoints = static_cast<int32_t>(integer("tentApothecaryBP", 10000));
	parsed.yurtBasisPoints = static_cast<int32_t>(integer("tentYurtBP", std::numeric_limits<int32_t>::max()));
	parsed.hutReductionBasisPoints = static_cast<int32_t>(integer("tentHutReductionBP", 10000));
	parsed.sanctuaryBasisPoints = static_cast<int32_t>(integer("tentSanctuaryBP", 7500));
	parsed.primaryTarget = static_cast<uint32_t>(integer("tentPrimaryTarget", std::numeric_limits<uint32_t>::max()));
	parsed.outgoingArmed = boolean("tentOutgoingArmed");
	parsed.normalActivation = boolean("tentNormalActivation");
	parsed.selectedAttack = boolean("tentSelectedAttack");
	parsed.validate();
	return parsed;
}

bool hasTentRiderUnitState(const JsonNode & unit)
{
	return !parseTentRiderUnitState(unit).empty();
}
}
