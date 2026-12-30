/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RoundMending.h"
#include "CBattleInfoCallback.h"
#include "HealingReceipt.h"
#include "Unit.h"
#include "../bonuses/BonusParameters.h"
#include "../mapObjects/CGHeroInstance.h"

namespace roundMending
{
int64_t fullHealth(const battle::Unit & unit)
{
	return int64_t{unit.unitBaseAmount()} * unit.getMaxHealth();
}

int64_t missingHealth(const battle::Unit & unit)
{
	// A stack that the hero cannot keep heals its wounds only.
	if(battle::livingPermanentHealingLevel(unit) == EHealLevel::HEAL)
		return int64_t{unit.getMaxHealth()} - unit.getFirstHPleft();
	return std::max<int64_t>(0, fullHealth(unit) - unit.getAvailableHealth());
}

std::vector<Mend> plan(const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero)
{
	std::vector<Mend> result;
	const auto rule = hero.getFirstBonus(Selector::type()(BonusType::WOUNDED_STACKS_MENDING));
	if(!rule || !rule->parameters || rule->val <= 0)
		return result;
	auto wounded = battle.battleGetUnitsIf([side](const battle::Unit * unit)
	{
		return unit->unitSide() == side && unit->alive() && !unit->isGhost() && !unit->isClone()
			&& unit->hasBonusOfType(BonusType::LIVING) && fullHealth(*unit) > 0 && missingHealth(*unit) > 0;
	});
	std::ranges::stable_sort(wounded, [](const battle::Unit * left, const battle::Unit * right)
	{
		return static_cast<double>(missingHealth(*left)) / static_cast<double>(fullHealth(*left))
			> static_cast<double>(missingHealth(*right)) / static_cast<double>(fullHealth(*right));
	});
	wounded.resize(std::min<size_t>(wounded.size(), std::max(0, rule->parameters->toNumber())));
	for(const auto * unit : wounded)
		result.push_back({unit, std::min(missingHealth(*unit), std::max<int64_t>(1, fullHealth(*unit) * rule->val / 100))});
	return result;
}
}
