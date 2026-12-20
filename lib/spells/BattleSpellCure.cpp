/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleSpellMechanics.h"
#include "CurePhysicalAffliction.h"
#include "NewHorizonsMagic.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../battle/HealingReceipt.h"
#include <vcmi/ServerCallback.h>
#include "../CRandomGenerator.h"
#include <limits>
#include <algorithm>
namespace spells
{
bool BattleSpellMechanics::canCastCure(Problem & problem, const CGHeroInstance * castingHero) const
{
	if(mode != Mode::HERO || !castingHero)
		return adaptGenericProblem(problem);

	const auto & rules = battle()->getBattle()->getMagicRules();
	for(const auto * unit : battle()->battleGetAllUnits(false))
	{
		if(!curePhysical::livingTarget(unit)
			|| !ownerMatches(unit, true) || !isReceptive(unit))
			continue;

		if(!curePhysical::eligibleKinds(rules, unit).empty()
			|| unit->healingCapacity(std::numeric_limits<int64_t>::max(),
				battle::livingPermanentHealingLevel(*unit), EHealPower::PERMANENT) > 0)
			return true;
	}
	return adaptProblem(ESpellCastProblem::NO_APPROPRIATE_TARGET, problem);
}
void BattleSpellMechanics::applyCureCleanse(ServerCallback * server, const Target & target, bool projection) const
{
	if(!server || !isNewHorizonsCure() || target.empty())
		return;
	const auto * unit = target.front().unitValue;
	if(!unit && target.front().hexValue.isValid())
		unit = battle()->battleGetUnitByPos(target.front().hexValue, true);
	if(!unit || !curePhysical::livingTarget(unit) || !ownerMatches(unit, true) || !isReceptive(unit))
		return;
	const auto choices = curePhysical::eligibleKinds(battle()->getBattle()->getMagicRules(), unit);
	if(choices.empty())
		return;
	std::string kind;
	if(projection)
	{
		kind = getCureProjectionKind();
		// A generic read-only preview must never select a favorable outcome.
		if(kind.empty())
			return;
		if(std::ranges::find(choices, kind) == choices.end())
			throw std::invalid_argument("Invalid projected Cure outcome");
	}
	else
	{
		const auto index = choices.size() == 1 ? 0 : server->getRNG()->nextInt(0, static_cast<int>(choices.size()) - 1);
		kind = choices[index];
	}
	curePhysical::applyRemoval(*server, *battle(), *unit, kind);
}

}
