/*
 * IBonusBearer.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "NativeBonusGraphAccess.h"

#include "IBonusBearer.h"
#include "BonusList.h"

int IBonusBearer::favorableCreatureAbilityChanceBasisPoints(int basePercentage) const
{
	NativeBonusGraphAccess graphAccess;
	if(basePercentage <= 0)
		return 0;
	if(basePercentage >= 100)
		return 10000;
	const auto type = BonusType::FAVORABLE_CREATURE_CHANCE_MULTIPLIER_BASIS_POINTS;
	const int multiplier = hasBonusOfType(type) ? std::clamp(valOfBonuses(type), 0, 10000) : 10000;
	return raisedAbilityChance(basePercentage * multiplier / 100);
}

int IBonusBearer::raisedAbilityChance(int basisPoints) const
{
	NativeBonusGraphAccess graphAccess;
	const auto type = BonusType::ABILITY_CHANCE_PERCENT;
	const int percent = basisPoints > 0 && hasBonusOfType(type) ? std::max(0, valOfBonuses(type)) : 0;
	return std::min(10000, basisPoints + basisPoints * percent / 100);
}

int IBonusBearer::valOfBonuses(const CSelector &selector, const std::string &cachingStr, int baseValue) const
{
	NativeBonusGraphAccess graphAccess;
	TConstBonusListPtr hlp = getAllBonuses(selector, cachingStr);
	return hlp->totalValue(baseValue);
}

bool IBonusBearer::hasBonus(const CSelector &selector, const std::string &cachingStr) const
{
	NativeBonusGraphAccess graphAccess;
	//TODO: We don't need to count all bonuses and could break on first matching
	return !getBonuses(selector, cachingStr)->empty();
}

TConstBonusListPtr IBonusBearer::getBonuses(const CSelector &selector, const std::string &cachingStr) const
{
	NativeBonusGraphAccess graphAccess;
	return getAllBonuses(selector, cachingStr);
}

TConstBonusListPtr IBonusBearer::getBonusesFrom(BonusSource source) const
{
	NativeBonusGraphAccess graphAccess;
	std::string cachingStr = "source_" + std::to_string(static_cast<int>(source));
	CSelector s = Selector::sourceTypeSel(source);
	return getBonuses(s, cachingStr);
}

TConstBonusListPtr IBonusBearer::getBonusesOfType(BonusType type) const
{
	NativeBonusGraphAccess graphAccess;
	std::string cachingStr = "type_" + std::to_string(static_cast<int>(type));
	CSelector s = Selector::type()(type);
	return getBonuses(s, cachingStr);
}

TConstBonusListPtr IBonusBearer::getBonusesOfType(BonusType type, BonusSubtypeID subtype) const
{
	NativeBonusGraphAccess graphAccess;
	std::string cachingStr = "type_" + std::to_string(static_cast<int>(type)) + "_" + std::to_string(subtype.getNum());
	CSelector s = Selector::typeSubtype(type, subtype);
	return getBonuses(s, cachingStr);
}

int IBonusBearer::applyBonuses(BonusType type, int baseValue) const
{
	NativeBonusGraphAccess graphAccess;
	//This part is performance-critical
	std::string cachingStr = "type_" + std::to_string(static_cast<int>(type));
	CSelector s = Selector::type()(type);
	return valOfBonuses(s, cachingStr, baseValue);
}

int IBonusBearer::valOfBonuses(BonusType type) const
{
	NativeBonusGraphAccess graphAccess;
	return applyBonuses(type, 0);
}

bool IBonusBearer::hasBonusOfType(BonusType type) const
{
	NativeBonusGraphAccess graphAccess;
	//This part is performance-critical
	std::string cachingStr = "type_" + std::to_string(static_cast<int>(type));

	CSelector s = Selector::type()(type);

	return hasBonus(s, cachingStr);
}

int IBonusBearer::valOfBonuses(BonusType type, BonusSubtypeID subtype) const
{
	NativeBonusGraphAccess graphAccess;
	//This part is performance-critical
	std::string cachingStr = "type_" + std::to_string(static_cast<int>(type)) + "_" + std::to_string(subtype.getNum());

	CSelector s = Selector::typeSubtype(type, subtype);

	return valOfBonuses(s, cachingStr);
}

bool IBonusBearer::hasBonusOfType(BonusType type, BonusSubtypeID subtype) const
{
	NativeBonusGraphAccess graphAccess;
	//This part is performance-critical
	std::string cachingStr = "type_" + std::to_string(static_cast<int>(type)) + "_" + std::to_string(subtype.getNum());

	CSelector s = Selector::typeSubtype(type, subtype);

	return hasBonus(s, cachingStr);
}

bool IBonusBearer::hasBonusFrom(BonusSource source, BonusSourceID sourceID) const
{
	NativeBonusGraphAccess graphAccess;
	std::string cachingStr = "source_" + std::to_string(static_cast<int>(source)) + "_" + std::to_string(sourceID.getNum());
	return hasBonus(Selector::source(source,sourceID), cachingStr);
}

bool IBonusBearer::hasBonusFrom(BonusSource source) const
{
	NativeBonusGraphAccess graphAccess;
	std::string cachingStr = "source_" + std::to_string(static_cast<int>(source));
	return hasBonus((Selector::sourceTypeSel(source)), cachingStr);
}

std::shared_ptr<const Bonus> IBonusBearer::getBonus(const CSelector &selector) const
{
	NativeBonusGraphAccess graphAccess;
	auto bonuses = getAllBonuses(selector);
	return bonuses->getFirst(Selector::all);
}
