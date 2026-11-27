/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/Destination.h"
#include <vector>
namespace spells { class Mechanics; }
namespace battle { class Unit; }
namespace battleSearch { class SearchBudget; }
namespace soulChainAI
{
struct SecondaryCandidate
{
	const battle::Unit * unit = nullptr;
	float value = 0;
};
/// Keep one ranked prefix per newly allowed target count. Legacy sets are
/// retained by the caller; candidate growth is linear in the visible roster.
void appendAdditionalTargets(spells::Mechanics &, const battle::Unit & primary,
	const std::vector<SecondaryCandidate> &, std::vector<battle::Target> &, battleSearch::SearchBudget *);
}
