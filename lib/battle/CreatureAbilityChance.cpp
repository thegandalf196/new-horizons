/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CreatureAbilityChance.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/IBonusBearer.h"
#include "../texts/PercentageFormatting.h"
#include <boost/algorithm/string/replace.hpp>
#include <algorithm>
namespace creatureAbilityChance
{
Rounding rounding(const IBonusBearer & unit, int percentageChance)
{
	const int chance = unit.favorableCreatureAbilityChanceBasisPoints(percentageChance);
	if(chance == std::clamp(percentageChance, 0, 100) * 100)
		return {percentageChance, 0};
	return {chance / 100, chance % 100};
}

int effectiveBasisPoints(const IBonusBearer & unit, int basisPoints)
{
	return basisPoints % 100 == 0 ? unit.favorableCreatureAbilityChanceBasisPoints(basisPoints / 100) : unit.raisedAbilityChance(basisPoints);
}

bool isChance(const Bonus & ability)
{
	switch(ability.type)
	{
	case BonusType::SPELL_AFTER_ATTACK:
	case BonusType::SPELL_BEFORE_ATTACK:
	case BonusType::DOUBLE_DAMAGE_CHANCE:
		return true;
	case BonusType::COMBAT_EVENT_TRIGGER:
		for(const char * script : {"core:deathStare", "core:destruction", "core:transmutation"})
			if(ability.subtype == BonusSubtypeID(ScriptID(ScriptID::decode(script))))
				return true;
		return false;
	default:
		return false;
	}
}

std::string amountText(const IBonusBearer & unit, int percentageChance)
{
	auto result = TextOperations::formatBasisPoints(effectiveBasisPoints(unit, percentageChance * 100));
	result.pop_back();
	return result;
}

std::string fillDescription(std::string text, const Bonus & ability, const IBonusBearer & unit)
{
	if(text.find("${val}") != std::string::npos)
	{
		const int amount = unit.valOfBonuses(ability.type, ability.subtype);
		boost::algorithm::replace_all(text, "${val}", isChance(ability) ? amountText(unit, amount) : std::to_string(amount));
	}
	return text;
}
}
