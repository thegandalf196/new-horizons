/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceBonusBridge.h"

#include "ResistanceAttack.h"
#include "ResistanceCollect.h"
#include "ResistanceSources.h"
#include "../../GameLibrary.h"
#include "../../spells/CSpellHandler.h"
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
	int32_t (*finalValue)(int32_t olderBasisPoints, int heroLevel);
};

int32_t bridgeEarthTide(int32_t older, int)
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
/// The part of the Earth tide that became Defense: +2 / +4 / +6 by rank, half at half strength.
int32_t bridgeEarthTideDefense(int32_t older)
{
	switch(older)
	{
	case 1500: return 2;
	case 2500: return 4;
	case 3500: return 6;
	case 750: return 1;
	case 1250: return 2;
	case 1750: return 3;
	default: return std::clamp((older - 500) / 500, 0, 6);
	}
}
/// 10 + 1 per level up to 30 becomes 10 + 0.5 per level up to 20.
int32_t bridgeHalvedGrowth(int32_t older, int) { return std::clamp(1000 + (older - 1000) / 2, 0, 2000); }
/// Sorsha's Shield and Sword: 10 + 0.5 per hero level, up to 25.
int32_t bridgeSorsha(int32_t, int heroLevel) { return levelGrownBasisPoints(1000, heroLevel, 2500); }
/// Marius's Demonic Solidarity: 8 + 0.5 per hero level, up to 20.
int32_t bridgeMarius(int32_t, int heroLevel) { return levelGrownBasisPoints(800, heroLevel, 2000); }
int32_t bridgeUpTo15(int32_t older, int) { return std::min(1500, older); }
int32_t bridgeUpTo10(int32_t older, int) { return std::min(1000, older); }

constexpr std::string_view RESISTANCE_BRIDGE_EARTH_TIDE = "new-horizons:elementalTides:earth";

constexpr std::array RESISTANCE_BRIDGE_RULES{
	BridgeRule{"new-horizons:elementalTides:earth", bridgeEarthTide},
	BridgeRule{"new-horizons:elementalTides:ebb", bridgeUpTo10},
	BridgeRule{"new-horizons:shroudOfMalassa.evasiveShroud", bridgeUpTo15},
	BridgeRule{"new-horizons:ordinary-passive:core:ryland:dendroidProtection", bridgeHalvedGrowth},
	BridgeRule{"new-horizons:conflux:core:ciele:physical", bridgeHalvedGrowth},
	BridgeRule{"new-horizons:conflux:*", bridgeUpTo15},
	BridgeRule{"new-horizons:ordinary-creature-specialty:core:sorsha:shieldAndSword", bridgeSorsha},
	BridgeRule{"new-horizons:ordinary-creature-specialty:core:marius:demonicSolidarity", bridgeMarius},
};

constexpr std::string_view RESISTANCE_BRIDGE_CHAOS_SPELL = "new-horizons:shieldOfChaos";

bool bridgeOlderType(BonusType type)
{
	return type == BonusType::GENERAL_DAMAGE_REDUCTION || type == BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS;
}

/// Shield of Chaos carries min(80%, 50% + 0.15% x Spell Power): its final value
/// is min(50, 35 + 0.15 x Spell Power). A cast that Metamagic reduced below the
/// spell's own floor of 50% keeps the same share of the new floor of 35.
int32_t bridgeShieldOfChaos(int32_t older)
{
	if(older < 5000)
		return older * 7 / 10;
	return std::min(3500 + (older - 5000), EFFECTIVE_CAP_BASIS_POINTS);
}

template<typename Each>
void bridgeVisit(const IBonusBearer & bearer, Kind kind, Each && each)
{
	static const CSelector general = Selector::type()(BonusType::GENERAL_DAMAGE_REDUCTION);
	static const CSelector physical = Selector::type()(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS);
	// Cache keys are built once: a unit with neither type costs two presence tests.
	static const std::string generalKey = "resistance_bridge_general_damage_reduction";
	static const std::string physicalKey = "resistance_bridge_physical_basis_points";
	const auto visit = [&](BonusType type, const CSelector & selector, const std::string & key)
	{
		if(!bearer.mayHaveBonusType(type))
			return;
		const auto list = bearer.getBonuses(selector, key);
		for(const auto & bonus : *list)
			if(bridgedAgainst(*bonus, kind))
				each(*bonus);
	};
	visit(BonusType::GENERAL_DAMAGE_REDUCTION, general, generalKey);
	visit(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, physical, physicalKey);
}

/// The name of a bridged source. An older description may read "Name: 40% less
/// physical damage ..."; the number belongs to the older rules, so only the
/// name is kept and the breakdown shows the final value beside it.
std::string bridgeLabel(const Bonus & bonus)
{
	auto label = sourceLabel(bonus);
	if(const auto colon = label.find(": "); colon != std::string::npos && colon > 0)
		label.resize(colon);
	return label;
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

bool isShieldOfChaos(const Bonus & bonus)
{
	if(bonus.source != BonusSource::SPELL_EFFECT || !LIBRARY || !LIBRARY->spellh)
		return false;
	const auto spell = bonus.sid.as<SpellID>();
	if(spell.getNum() < 0 || static_cast<size_t>(spell.getNum()) >= LIBRARY->spellh->size())
		return false;
	return spell.toSpell()->getJsonKey() == RESISTANCE_BRIDGE_CHAOS_SPELL;
}

int32_t bridgedValue(const Bonus & bonus, int heroLevel)
{
	if(!bridgeOlderType(bonus.type) || bonus.val <= 0)
		return 0;
	const int32_t older = bonus.type == BonusType::GENERAL_DAMAGE_REDUCTION ? std::min(bonus.val, 100) * 100 : bonus.val;
	if(bonus.valType != BonusValueType::ADDITIVE_VALUE && bonus.valType != BonusValueType::BASE_NUMBER
		&& bonus.valType != BonusValueType::INDEPENDENT_MAX)
		return 0;
	// The spell is recognised by its source, never by the way its value stacks.
	if(isShieldOfChaos(bonus))
		return bridgeShieldOfChaos(older);
	for(const auto & rule : RESISTANCE_BRIDGE_RULES)
	{
		const bool prefix = rule.stacking.ends_with('*');
		const auto key = prefix ? rule.stacking.substr(0, rule.stacking.size() - 1) : rule.stacking;
		if(prefix ? std::string_view(bonus.stacking).starts_with(key) : bonus.stacking == key)
			return rule.finalValue(older, heroLevel);
	}
	return std::min(older, EFFECTIVE_CAP_BASIS_POINTS);
}

int64_t bridgedBasisPoints(const IBonusBearer & bearer, Kind kind, int heroLevel)
{
	int64_t sum = 0;
	int32_t largest = 0;
	bridgeVisit(bearer, kind, [&](const Bonus & bonus)
	{
		if(bonus.valType == BonusValueType::INDEPENDENT_MAX)
			largest = std::max(largest, bridgedValue(bonus, heroLevel));
		else
			sum += bridgedValue(bonus, heroLevel);
	});
	return sum + largest;
}

void appendBridgedSources(const IBonusBearer & bearer, Kind kind, std::vector<Source> & sources, int heroLevel)
{
	std::optional<Source> largest;
	bridgeVisit(bearer, kind, [&](const Bonus & bonus)
	{
		const int32_t value = bridgedValue(bonus, heroLevel);
		if(value <= 0)
			return;
		Source source{bonus.source, bonus.sid, bridgeLabel(bonus), value, true};
		if(bonus.valType != BonusValueType::INDEPENDENT_MAX)
			sources.push_back(std::move(source));
		else if(!largest || largest->basisPoints < value)
			largest = std::move(source);
	});
	if(largest)
		sources.push_back(std::move(*largest));
}

void appendEarthTideDefense(const JsonNode & magicRules, std::vector<Bonus> & tideBonuses)
{
	if(tideBonuses.empty() || !rulesActive(magicRules))
		return;
	std::vector<Bonus> defense;
	for(const auto & bonus : tideBonuses)
	{
		if(bonus.type != BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS || bonus.stacking != RESISTANCE_BRIDGE_EARTH_TIDE)
			continue;
		const int points = bridgeEarthTideDefense(bonus.val);
		if(points <= 0)
			continue;
		// A copy keeps the tide's duration, source, stacking key and name.
		Bonus added = bonus;
		added.type = BonusType::PRIMARY_SKILL;
		added.subtype = BonusSubtypeID(PrimarySkill::DEFENSE);
		added.val = points;
		defense.push_back(std::move(added));
	}
	tideBonuses.insert(tideBonuses.end(), defense.begin(), defense.end());
}

bool ignoresPenetration(const IBonusBearer & bearer)
{
	static const CSelector physical = Selector::type()(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS);
	static const std::string key = "resistance_bridge_physical_basis_points";
	// The cast marks its physical bonus, which every Shield of Chaos carries.
	if(!bearer.mayHaveBonusType(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS))
		return false;
	const auto list = bearer.getBonuses(physical, key);
	for(const auto & bonus : *list)
		if(bonus->stacking == PARADOX_SHIELD_STACKING && isShieldOfChaos(*bonus))
			return true;
	return false;
}
}

VCMI_LIB_NAMESPACE_END
