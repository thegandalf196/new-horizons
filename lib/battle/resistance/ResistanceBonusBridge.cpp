/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceBonusBridge.h"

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
struct BridgeRule
{
	/// Matches the bonus's stacking key: whole, or as a prefix when it ends in '*'.
	std::string_view stacking;
	int32_t (*finalValue)(int32_t olderBasisPoints);
};

int32_t bridgeEarthTide(int32_t older)
{
	// 15 / 25 / 35 by rank become 10 / 15 / 20; a half-strength tide gives half.
	switch(older)
	{
	case 1500: return 1000;
	case 2500: return 1500;
	case 3500: return 2000;
	case 750: return 500;
	case 1250: return 750;
	case 1750: return 1000;
	default: return std::min(2000, older * 4 / 7);
	}
}
/// 10 + 1 per level up to 30 becomes 10 + 0.5 per level up to 20.
int32_t bridgeHalvedGrowth(int32_t older) { return std::clamp(1000 + (older - 1000) / 2, 0, 2000); }
int32_t bridgeSorsha(int32_t older) { return std::min(2500, older * 5 / 8); }
int32_t bridgeUpTo20(int32_t older) { return std::min(2000, older); }
int32_t bridgeUpTo15(int32_t older) { return std::min(1500, older); }
int32_t bridgeUpTo10(int32_t older) { return std::min(1000, older); }

constexpr std::array RESISTANCE_BRIDGE_RULES{
	BridgeRule{"new-horizons:elementalTides:earth", bridgeEarthTide},
	BridgeRule{"new-horizons:elementalTides:ebb", bridgeUpTo10},
	BridgeRule{"new-horizons:shroudOfMalassa.evasiveShroud", bridgeUpTo15},
	BridgeRule{"new-horizons:ordinary-passive:core:ryland:dendroidProtection", bridgeHalvedGrowth},
	BridgeRule{"new-horizons:conflux:core:ciele:physical", bridgeHalvedGrowth},
	BridgeRule{"new-horizons:conflux:*", bridgeUpTo15},
	BridgeRule{"new-horizons:ordinary-creature-specialty:core:sorsha:shieldAndSword", bridgeSorsha},
	BridgeRule{"new-horizons:ordinary-creature-specialty:core:marius:demonicSolidarity", bridgeUpTo20},
};

bool bridgeOlderType(BonusType type)
{
	return type == BonusType::GENERAL_DAMAGE_REDUCTION || type == BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS;
}

/// Shield of Chaos carries min(80%, 50% + 0.15% x Spell Power) as "the largest
/// only"; its final value is min(50, 35 + 0.15 x Spell Power).
int32_t bridgeLargestOnly(int32_t older)
{
	return std::clamp(3500 + (std::min(older, 8000) - 5000), 0, EFFECTIVE_CAP_BASIS_POINTS);
}

template<typename Each>
void bridgeVisit(const IBonusBearer & bearer, Kind kind, Each && each)
{
	static const CSelector general = Selector::type()(BonusType::GENERAL_DAMAGE_REDUCTION);
	static const CSelector physical = Selector::type()(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS);
	const auto visit = [&](BonusType type, const CSelector & selector, const std::string & key)
	{
		if(!bearer.mayHaveBonusType(type))
			return;
		const auto list = bearer.getBonuses(selector, key);
		for(const auto & bonus : *list)
			if(bridgedAgainst(*bonus, kind))
				each(*bonus);
	};
	visit(BonusType::GENERAL_DAMAGE_REDUCTION, general, "resistance_bridge_general_damage_reduction");
	visit(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, physical, "resistance_bridge_physical_basis_points");
}
}

bool bridgedAgainst(const Bonus & bonus, Kind kind)
{
	if(!bridgeOlderType(bonus.type) || kind == Kind::MAGIC)
		return false;
	if(bonus.effectRange == (kind == Kind::MELEE ? BonusLimitEffect::ONLY_DISTANCE_FIGHT : BonusLimitEffect::ONLY_MELEE_FIGHT))
		return false;
	if(bonus.type == BonusType::GENERAL_DAMAGE_REDUCTION)
	{
		if(bonus.subtype == BonusSubtypeID(BonusCustomSubtype::damageTypeMelee))
			return kind == Kind::MELEE;
		if(bonus.subtype == BonusSubtypeID(BonusCustomSubtype::damageTypeRanged))
			return kind == Kind::RANGED;
	}
	return true;
}

int32_t bridgedValue(const Bonus & bonus)
{
	if(!bridgeOlderType(bonus.type) || bonus.val <= 0)
		return 0;
	const int32_t older = bonus.type == BonusType::GENERAL_DAMAGE_REDUCTION ? std::min(bonus.val, 100) * 100 : bonus.val;
	if(bonus.valType == BonusValueType::INDEPENDENT_MAX)
		return bridgeLargestOnly(older);
	if(bonus.valType != BonusValueType::ADDITIVE_VALUE && bonus.valType != BonusValueType::BASE_NUMBER)
		return 0;
	for(const auto & rule : RESISTANCE_BRIDGE_RULES)
	{
		const bool prefix = rule.stacking.ends_with('*');
		const auto key = prefix ? rule.stacking.substr(0, rule.stacking.size() - 1) : rule.stacking;
		if(prefix ? std::string_view(bonus.stacking).starts_with(key) : bonus.stacking == key)
			return rule.finalValue(older);
	}
	return std::min(older, EFFECTIVE_CAP_BASIS_POINTS);
}

int64_t bridgedBasisPoints(const IBonusBearer & bearer, Kind kind)
{
	int64_t sum = 0;
	int32_t largest = 0;
	bridgeVisit(bearer, kind, [&](const Bonus & bonus)
	{
		if(bonus.valType == BonusValueType::INDEPENDENT_MAX)
			largest = std::max(largest, bridgedValue(bonus));
		else
			sum += bridgedValue(bonus);
	});
	return sum + largest;
}

void appendBridgedSources(const IBonusBearer & bearer, Kind kind, std::vector<Source> & sources)
{
	std::optional<Source> largest;
	bridgeVisit(bearer, kind, [&](const Bonus & bonus)
	{
		const int32_t value = bridgedValue(bonus);
		if(value <= 0)
			return;
		Source source{bonus.source, bonus.sid, sourceLabel(bonus), value, true};
		if(bonus.valType != BonusValueType::INDEPENDENT_MAX)
			sources.push_back(std::move(source));
		else if(!largest || largest->basisPoints < value)
			largest = std::move(source);
	});
	if(largest)
		sources.push_back(std::move(*largest));
}

bool ignoresPenetration(const IBonusBearer &)
{
	return false;
}
}

VCMI_LIB_NAMESPACE_END
