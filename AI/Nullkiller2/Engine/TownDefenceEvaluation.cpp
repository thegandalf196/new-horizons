/* Part of VCMI engine. GPL-2.0-or-later; see license.txt and AUTHORS. */
#include "StdInc.h"
#include "TownDefenceEvaluation.h"
#include "TownSpecializationValuation.h"
#include "Nullkiller.h"
#include "../Markers/DefendTown.h"
#include "../../../lib/mapObjects/CGTownInstance.h"

namespace NK2AI
{
// Shared with hero-chain evaluation in PriorityEvaluator.cpp.
void addTileDanger(EvaluationContext &, const int3 &, uint8_t, uint64_t);

void DefendTownEvaluator::buildEvaluationContext(EvaluationContext & evaluationContext, Goals::TSubgoal task) const
{
	if(task->goalType != Goals::DEFEND_TOWN)
		return;

	Goals::DefendTown & defendTown = dynamic_cast<Goals::DefendTown &>(*task);
	const CGTownInstance * town = defendTown.town;
	auto & threat = defendTown.getThreat();

	auto strategicalValue = evaluationContext.evaluator.getStrategicalValue(town);

	float multiplier = 1;

	if(threat.turn < defendTown.getTurn())
		multiplier /= 1 + (defendTown.getTurn() - threat.turn);

	multiplier /= 1.0f + threat.turn / 5.0f;

	if(defendTown.getTurn() > 0 && defendTown.isCounterAttack())
	{
		auto ourSpeed = defendTown.hero->movementPointsLimit();
		auto enemySpeed = threat.heroPtr.get()->movementPointsLimit();

		if(enemySpeed > ourSpeed) multiplier *= 0.7f;
	}

	auto dailyIncome = town->dailyIncome()[EGameResID::GOLD] + townSpecializationDailyGoldValue(*town);
	auto armyGrowth = evaluationContext.evaluator.townArmyGrowth(town);

	evaluationContext.armyGrowth += armyGrowth * multiplier;
	evaluationContext.goldReward += dailyIncome * 5 * multiplier;

	if(evaluationContext.evaluator.aiNk->buildAnalyzer->getDevelopmentInfo().size() == 1)
		vstd::amax(evaluationContext.strategicalValue, 2.5f * multiplier * strategicalValue);
	else
		evaluationContext.addNonCriticalStrategicalValue(1.7f * multiplier * strategicalValue);

	evaluationContext.defenseValue = town->fortLevel();
	evaluationContext.isDefend = true;
	evaluationContext.threatTurns = threat.turn;
	if(defendTown.isCaravanDelivery())
	{
		vstd::amax(evaluationContext.turn, defendTown.getTurn());
		evaluationContext.movementCost += defendTown.getTurn();
		evaluationContext.armyInvolvement += static_cast<float>(defendTown.getDefenceStrength());
	}

	vstd::amax(evaluationContext.danger, defendTown.getThreat().danger);
	vstd::amax(evaluationContext.threat, defendTown.getThreat().danger);
	addTileDanger(evaluationContext, town->visitablePos(), defendTown.getTurn(), defendTown.getDefenceStrength());
}
}
