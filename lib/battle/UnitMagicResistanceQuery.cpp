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
#include "NewHorizonsTentRiders.h"
#include "NewHorizonsNecromancyCombat.h"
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
	const int resistance = unit->valOfBonuses(BonusType::MAGIC_RESISTANCE);
	const int intrinsic = unit->necromancyCombatPassives().magicResistancePercent;
	int auraResistance = 0;
	for(const auto * adjacent : adjacentUnits(*unit))
	{
		if(adjacent->unitOwner() == unit->unitOwner())
			auraResistance = std::max(auraResistance, adjacent->valOfBonuses(BonusType::SPELL_RESISTANCE_AURA));
	}
	const int equipment = newHorizonsEquipment::tentRiders(*unit).sanctuaryBasisPoints;
	if(equipment <= 0)
		return combinedMagicResistance(resistance, intrinsic, auraResistance, newHorizonsRulesActive()) * 100;
	const int64_t ordinary = std::clamp<int64_t>(int64_t{std::clamp(resistance, 0, 100)} * 100
		+ int64_t{intrinsic} * 100 + equipment, 0, 10000);
	const int64_t aura = std::clamp(auraResistance, 0, 100) * 100;
	const auto combined = (100000000 - (10000 - ordinary) * (10000 - aura)) / 10000;
	return static_cast<int>(std::min<int64_t>(combined, newHorizonsRulesActive() ? 7500 : 10000));
}

int CBattleInfoCallback::battleGetMagicResistance(const battle::Unit * unit) const
{
	return LiveMagicResistanceQuery(*this).query(unit);
}


int CBattleInfoCallback::battleGetMagicResistanceBasisPoints(const battle::Unit * unit) const
{
	return LiveMagicResistanceQuery(*this).queryBasisPoints(unit);
}
