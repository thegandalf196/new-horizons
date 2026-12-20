/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceMagicBridge.h"

#include "ResistanceCollect.h"
#include "../../bonuses/Bonus.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"
#include "../../bonuses/IBonusBearer.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
constexpr std::array magicBridgeTypes = {BonusType::SPELL_DAMAGE_REDUCTION, BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS,
	BonusType::MAGIC_RESISTANCE};

template<typename Visitor>
void magicBridgeVisit(const IBonusBearer & bearer, Visitor && visit)
{
	static const std::array<CSelector, 3> selectors = {Selector::type()(magicBridgeTypes[0]), Selector::type()(magicBridgeTypes[1]),
		Selector::type()(magicBridgeTypes[2])};
	static const std::array<std::string, 3> keys = {"resistance_magic_bridge_percent", "resistance_magic_bridge_basis_points",
		"resistance_magic_bridge_resistance"};
	for(size_t index = 0; index < magicBridgeTypes.size(); ++index)
	{
		if(!bearer.mayHaveBonusType(magicBridgeTypes[index]))
			continue;
		const auto list = bearer.getBonuses(selectors[index], keys[index]);
		for(const auto & bonus : *list)
			if(magicBridged(*bonus))
				visit(*bonus);
	}
}
}

bool magicBridged(const Bonus & bonus)
{
	if(!vstd::contains(magicBridgeTypes, bonus.type) || bonus.val <= 0)
		return false;
	if(bonus.valType != BonusValueType::ADDITIVE_VALUE && bonus.valType != BonusValueType::BASE_NUMBER
		&& bonus.valType != BonusValueType::INDEPENDENT_MAX)
		return false;
	// MAGIC_RESISTANCE has no school; a reduction counts when it names every school or none.
	return bonus.type == BonusType::MAGIC_RESISTANCE || bonus.subtype == BonusSubtypeID(SpellSchool::ANY)
		|| bonus.subtype == BonusSubtypeID();
}

int32_t magicBridgedValue(const Bonus & bonus)
{
	if(!magicBridged(bonus))
		return 0;
	const int64_t older = bonus.type == BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS ? bonus.val : int64_t{bonus.val} * 100;
	return static_cast<int32_t>(std::min<int64_t>(older, EFFECTIVE_CAP_BASIS_POINTS));
}

int64_t magicBridgedBasisPoints(const IBonusBearer & bearer)
{
	int64_t sum = 0;
	int32_t largest = 0;
	magicBridgeVisit(bearer, [&](const Bonus & bonus)
	{
		if(bonus.valType == BonusValueType::INDEPENDENT_MAX)
			largest = std::max(largest, magicBridgedValue(bonus));
		else
			sum += magicBridgedValue(bonus);
	});
	return sum + largest;
}

void appendMagicBridgedSources(const IBonusBearer & bearer, std::vector<Source> & sources)
{
	std::optional<Source> largest;
	magicBridgeVisit(bearer, [&](const Bonus & bonus)
	{
		Source source;
		source.sourceType = bonus.source;
		source.sourceId = bonus.sid;
		source.label = sourceLabel(bonus);
		source.basisPoints = magicBridgedValue(bonus);
		if(bonus.valType != BonusValueType::INDEPENDENT_MAX)
			sources.push_back(std::move(source));
		else if(!largest || source.basisPoints > largest->basisPoints)
			largest = std::move(source);
	});
	if(largest)
		sources.push_back(std::move(*largest));
}
}

VCMI_LIB_NAMESPACE_END
