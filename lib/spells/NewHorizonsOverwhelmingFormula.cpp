/*
 * NewHorizonsOverwhelmingFormula.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "NewHorizonsOverwhelmingFormula.h"
#include "MagicalDamageReduction.h"
#include "MagicHitForCast.h"
#include "CSpell.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"

namespace spells
{
std::optional<SetOverwhelmingFormulaState> overwhelmingFormulaClaim(
	const CBattleInfoCallback & battle, const CSpell * spell,
	BattleSide casterSide, uint64_t castToken, const std::vector<BattleStackAttacked> & hits)
{
	const auto * state = battle.getBattle();
	if(castToken == 0 || !state || !spell || !spell->isMagical())
		return std::nullopt;
	const auto & previous = state->getOverwhelmingFormulaState(casterSide);
	if(previous.winningCastToken != 0 || !previous.canPenetrate(castToken))
		return std::nullopt;
	auto claimed = previous;
	for(const auto & hit : hits)
	{
		const auto * target = battle.battleGetUnitByID(hit.stackAttacked);
		// The accepted magical cast supplies provenance. Scripted damageUnit
		// injuries do not carry SPELL_EFFECT even though their health state records
		// magical casualties, so packet flags alone cannot classify this injury.
		if(!target || hit.damageAmount <= 0
			|| battle.battleGetOwner(target) == battle.sideToPlayer(casterSide))
			continue;
		// Under the Resistance rules a protected target is one with Magic Resistance.
		const auto shown = resistance::shownMagicResistance(battle, *target);
		const bool protectedTarget = shown ? *shown > 0 : spell->hasApplicableMagicalDamageReduction(target,
			battle.battleGetHoldTheLineMagicalReductionBasisPoints(target),
			battle.battleGetPerkMagicalReductionBasisPoints(target), true);
		if(!claimed.claimActualDamage(castToken, true, hit.damageAmount, protectedTarget))
			continue;
		SetOverwhelmingFormulaState result;
		result.battleID = state->getBattleID();
		result.side = casterSide;
		result.state = claimed;
		return result;
	}
	return std::nullopt;
}
}
