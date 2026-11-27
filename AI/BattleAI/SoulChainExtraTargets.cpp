/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SoulChainExtraTargets.h"
#include "SearchBudget.h"
#include "../../lib/battle/NewHorizonsSoulChain.h"
#include "../../lib/spells/ISpellMechanics.h"
namespace soulChainAI
{
void appendAdditionalTargets(spells::Mechanics & mechanics, const battle::Unit & primary,
	const std::vector<SecondaryCandidate> & ranked, std::vector<battle::Target> & result,
	battleSearch::SearchBudget * budget)
{
	const auto * battle = mechanics.battle();
	if(!battle) return;
	const auto maximum = std::min(ranked.size() + 1,
		static_cast<size_t>(newHorizonsSoulChain::maximumTargets(*battle, mechanics.getCasterSide())));
	if(maximum <= static_cast<size_t>(newHorizonsSoulChain::MAX_TARGETS)) return;
	battle::Target selected{battle::Destination(&primary)};
	for(size_t index = 0; index + 1 < maximum; ++index)
	{
		battleSearch::require(budget, battleSearch::WorkKind::Generation);
		selected.emplace_back(ranked[index].unit);
		if(selected.size() <= static_cast<size_t>(newHorizonsSoulChain::MAX_TARGETS)) continue;
		if(newHorizonsSoulChain::validEnemyTargetSet(*battle, mechanics.getCasterSide(), selected)
			&& mechanics.canBeCastAt(selected)) result.push_back(selected);
	}
}
}
