/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "JsonBonusFortressParameters.h"
#include "../bonuses/BonusParameters.h"
#include "../battle/NewHorizonsSpecialtyProcs.h"

namespace JsonBonusFortressParameters
{
std::shared_ptr<const BonusParameters> parse(BonusType type, const std::string & stacking, const JsonNode & value)
{
	if(stacking != "new-horizons:broghild:scaledVenom")
		return nullptr;
	if((type != BonusType::POISON && type != BonusType::STACK_HEALTH)
		|| value.getType() != JsonNode::JsonType::DATA_INTEGER || value.Integer() < 1 || value.Integer() > 100)
		throw std::runtime_error("Scaled Wyvern Poison addInfo requires a scalar ramp from 1 to 100");
	return std::make_shared<BonusParameters>(static_cast<int32_t>(value.Integer()));
}

JsonNode toJson(const Bonus & bonus)
{
	if(bonus.stacking != "new-horizons:broghild:scaledVenom")
		return bonus.parameters->toJsonNode();
	(void)newHorizonsSpecialtyProcs::isStrongWyvernPoison(&bonus);
	JsonNode result;
	result.Integer() = bonus.parameters->toNumber();
	return result;
}

}
