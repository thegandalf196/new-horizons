/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CartIgnition.h"
#include "../json/JsonNode.h"
#include "../serializer/JsonSerializeFormat.h"
#include <limits>
#include <stdexcept>

namespace battle
{
bool CartIgnitionState::empty() const noexcept
{
	return !hex.isValid() && damage == 0 && source == 0 && !armed;
}

void CartIgnitionState::beginActivation(bool resumedWait) noexcept
{
	if(!resumedWait && !empty())
		armed = true;
}

bool CartIgnitionState::apply(BattleHex targetHex, int64_t fireDamage, uint32_t attackerId) noexcept
{
	if(!targetHex.isAvailable() || fireDamage <= 0)
		return false;
	if(!empty() && fireDamage <= damage)
		return false;
	hex = targetHex;
	damage = fireDamage;
	source = attackerId;
	armed = false;
	return true;
}

void CartIgnitionState::validate() const
{
	if(empty())
		return;
	if(!hex.isAvailable() || damage <= 0)
		throw std::runtime_error("Invalid Hellforge ignition state");
}

void CartIgnitionState::serializeJson(JsonSerializeFormat & handler)
{
	int32_t hexInt = hex.toInt();
	handler.serializeInt("cartIgnitionHex", hexInt, int32_t{BattleHex::INVALID});
	if(!handler.saving)
		hex = BattleHex(hexInt);
	handler.serializeInt("cartIgnitionDamage", damage, int64_t{0});
	uint32_t sourceVal = source;
	handler.serializeInt("cartIgnitionSource", sourceVal, uint32_t{0});
	if(!handler.saving)
		source = sourceVal;
	handler.serializeBool("cartIgnitionArmed", armed, false);
	validate();
}

CartIgnitionState parseCartIgnitionUnitState(const JsonNode & unit)
{
	CartIgnitionState parsed;
	const auto & state = unit["state"];
	if(state.isNull())
		return parsed;
	if(!state.isStruct())
		throw std::runtime_error("Cart ignition unit state must be an object");
	const auto & hexNode = state["cartIgnitionHex"];
	if(!hexNode.isNull())
	{
		if(hexNode.getType() != JsonNode::JsonType::DATA_INTEGER)
			throw std::runtime_error("Invalid Hellforge ignition hex");
		parsed.hex = BattleHex(static_cast<int16_t>(hexNode.Integer()));
	}
	const auto & dmgNode = state["cartIgnitionDamage"];
	if(!dmgNode.isNull())
	{
		if(dmgNode.getType() != JsonNode::JsonType::DATA_INTEGER || dmgNode.Integer() < 0)
			throw std::runtime_error("Invalid Hellforge ignition damage");
		parsed.damage = dmgNode.Integer();
	}
	const auto & srcNode = state["cartIgnitionSource"];
	if(!srcNode.isNull())
	{
		if(srcNode.getType() != JsonNode::JsonType::DATA_INTEGER || srcNode.Integer() < 0
			|| srcNode.Integer() > std::numeric_limits<uint32_t>::max())
			throw std::runtime_error("Invalid Hellforge ignition source");
		parsed.source = static_cast<uint32_t>(srcNode.Integer());
	}
	const auto & armedNode = state["cartIgnitionArmed"];
	if(!armedNode.isNull())
	{
		if(!armedNode.isBool())
			throw std::runtime_error("Invalid Hellforge ignition armed flag");
		parsed.armed = armedNode.Bool();
	}
	parsed.validate();
	return parsed;
}

bool hasCartIgnitionUnitState(const JsonNode & unit)
{
	return !parseCartIgnitionUnitState(unit).empty();
}
}
