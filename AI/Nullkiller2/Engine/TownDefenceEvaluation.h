/* Part of VCMI engine. GPL-2.0-or-later; see license.txt and AUTHORS. */
#pragma once

#include "PriorityEvaluator.h"

namespace NK2AI
{
class DefendTownEvaluator : public IEvaluationContextBuilder
{
public:
	void buildEvaluationContext(EvaluationContext & context, Goals::TSubgoal task) const override;
};
}
