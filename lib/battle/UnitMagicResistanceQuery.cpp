/*
 * UnitMagicResistanceQuery.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "UnitMagicResistanceQuery.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "Unit.h"
#include "NewHorizonsNecromancyCombat.h"
#include "resistance/ResistanceAttack.h"
#include "../spells/NewHorizonsMagic.h"
#include <algorithm>

namespace
{
constexpr int NEW_HORIZONS_MAGIC_RESISTANCE_CAP_PERCENT = 75;

class LiveMagicResistanceQuery final : public battle::UnitMagicResistanceQuery
{
	const CBattleInfoCallback & callback;
public:
	explicit LiveMagicResistanceQuery(const CBattleInfoCallback & callback) : callback(callback) {}
protected:
	battle::Units adjacentUnits(const battle::Unit & unit) const override
	{
		return callback.battleAdjacentUnits(&unit);
	}
	bool newHorizonsRulesActive() const override
	{
		const auto * battleState = callback.getBattle();
		return battleState && newHorizonsMagic::rulesActive(battleState->getMagicRules());
	}
	bool resistanceRulesActive() const override
	{
		const auto * battleState = callback.getBattle();
		return battleState && resistance::rulesActive(battleState->getMagicRules());
	}
};
}

int battle::combinedMagicResistance(int ordinary, int intrinsic, int aura, bool newHorizonsRules)
{
	const int base = std::clamp(ordinary, 0, 100);
	const int resistance = static_cast<int>(std::clamp<int64_t>(static_cast<int64_t>(base) + intrinsic, 0, 100));
	const int auraResistance = std::clamp(aura, 0, 100);
	// Independent sources retain legacy integer flooring, not float rounding.
	const int combinedResistance = (10000 - (100 - resistance) * (100 - auraResistance)) / 100;
	const int maximumResistance = newHorizonsRules ? NEW_HORIZONS_MAGIC_RESISTANCE_CAP_PERCENT : 100;
	return std::min(combinedResistance, maximumResistance);
}

int battle::UnitMagicResistanceQuery::query(const Unit * unit) const
{
	return queryBasisPoints(unit) / 100;
}

int battle::UnitMagicResistanceQuery::queryBasisPoints(const Unit * unit) const
{
	if(!unit)
		return 0;
	requireSubject(*unit);
	// Under the Resistance rules Magic Resistance shrinks what lands; nothing rolls.
	if(resistanceRulesActive())
		return 0;
	const int resistance = unit->valOfBonuses(BonusType::MAGIC_RESISTANCE);
	const int intrinsic = unit->necromancyCombatPassives().magicResistancePercent;
	int auraResistance = 0;
	for(const auto * adjacent : adjacentUnits(*unit))
	{
		if(adjacent->unitOwner() == unit->unitOwner())
			auraResistance = std::max(auraResistance, adjacent->valOfBonuses(BonusType::SPELL_RESISTANCE_AURA));
	}
	return combinedMagicResistance(resistance, intrinsic, auraResistance, newHorizonsRulesActive()) * 100;
}

int CBattleInfoCallback::battleGetMagicResistance(const battle::Unit * unit) const
{
	return LiveMagicResistanceQuery(*this).query(unit);
}


int CBattleInfoCallback::battleGetMagicResistanceBasisPoints(const battle::Unit * unit) const
{
	return LiveMagicResistanceQuery(*this).queryBasisPoints(unit);
}
