/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HealingPreview.h"
#include "CUnitState.h"
#include "../bonuses/ProjectedBonusView.h"
#include "../bonuses/BonusList.h"
#include <algorithm>
#include <tuple>

namespace battle
{
namespace
{
bool sameRemovalIdentity(const Bonus & a, const Bonus & b)
{
	return std::tie(a.duration, a.type, a.subtype, a.source, a.val, a.sid, a.valType, a.effectRange)
		== std::tie(b.duration, b.type, b.subtype, b.source, b.val, b.sid, b.valType, b.effectRange);
}

class CleansedBonusView final : public ProjectedBonusView
{
	const battle::Unit & source;
	const std::vector<Bonus> removed;
	const battle::Unit * evaluated = nullptr;

	TBonusListPtr filter(TConstBonusListPtr input) const
	{
		auto result = std::make_shared<BonusList>();
		for(const auto & bonus : *input)
			if(!std::ranges::any_of(removed, [&](const Bonus & candidate)
			{
				return sameRemovalIdentity(*bonus, candidate);
			}))
				result->push_back(bonus);
		return result;
	}
public:
	CleansedBonusView(const battle::Unit & source, std::vector<Bonus> removed)
		: source(source), removed(std::move(removed))
	{
	}
	void bind(const battle::Unit & unit) { evaluated = &unit; }
	const battle::Unit * evaluatedUnit() const override { return evaluated; }
	const battle::Unit * completeOwnedFormSource() const override { return &source; }
	void onBattleFormChanged(const battle::CUnitState &) const override {}
	TConstBonusListPtr getAllBonuses(const CSelector & selector, const std::string & caching = {}) const override
	{
		(void)caching;
		auto result = filter(source.getUnstackedBonuses(selector));
		result->stackBonuses();
		return result;
	}
	TConstBonusListPtr getUnstackedBonuses(const CSelector & selector) const override
	{
		return filter(source.getUnstackedBonuses(selector));
	}
	int32_t getTreeVersion() const override { return source.getTreeVersion(); }
};

}
HealInfo previewHealingAfterRemoval(const Unit & unit, const std::vector<Bonus> & removed,
	int64_t amount, EHealLevel level, EHealPower power)
{
	return previewHealingAfterRemoval(unit, removed,
		[amount](const Unit &) { return amount; }, level, power);
}
HealInfo previewHealingAfterRemoval(const Unit & unit, const std::vector<Bonus> & removed,
	const std::function<int64_t(const Unit &)> & budget, EHealLevel level, EHealPower power)
{
	HealInfo result;
	withBonusesRemoved(unit, removed, [&](CUnitState & copy)
	{
		auto amount = budget(copy);
		result = copy.heal(amount, level, power);
	});
	return result;
}
void withBonusesRemoved(const Unit & unit, const std::vector<Bonus> & removed,
	const std::function<void(CUnitState &)> & inspect)
{
	auto snapshot = unit.acquireState();
	if(!removed.empty())
		snapshot->preserveCreatureHealthOnCapacityIncrease();
	CleansedBonusView bonuses(unit, removed);
	CUnitStateDetached copy(&unit, &bonuses);
	bonuses.bind(copy);
	copy = *snapshot;
	copy.normalizeCapacityHealth();
	inspect(copy);
}
}
