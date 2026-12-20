/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementUnit.h"

#include "../NewHorizonsFrozen.h"
#include "../StackEffectRefresh.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"
#include "../../bonuses/ProjectedBonusView.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
/// The walked unit's bonuses: those of the plain copy, kept in step with the walked state,
/// less the effects a blow ended, plus the effects a blow added.
class WalkedUnit::Bonuses final : public ProjectedBonusView
{
	CUnitState & source;
	const CUnitState * evaluated = nullptr;
	std::vector<CSelector> ended;
	std::vector<std::shared_ptr<Bonus>> added;
	int32_t revision = 0;
	mutable uint64_t synced = 0;
	mutable int32_t cacheTree = 0;
	mutable int32_t cacheRevision = -1;
	mutable uint64_t cacheSynced = 0;
	mutable std::unordered_map<std::string, TConstBonusListPtr> cachedAll;
	bool holding = true; ///< while the walked state is copied from the source

	/// Count and health decide count-dependent bonuses: the source follows the walked state.
	void sync() const
	{
		if(holding || evaluated->getStateRevision() == synced)
			return;
		source = *evaluated;
		synced = evaluated->getStateRevision();
	}

	TBonusListPtr own(const CSelector & selector) const
	{
		sync();
		auto result = std::make_shared<BonusList>();
		const auto sourceBonuses = source.getBonusesBeforeCreatureAbilitySuppression(selector, {}, true);
		for(const auto & bonus : *sourceBonuses)
			if(std::ranges::none_of(ended, [&bonus](const CSelector & gone) { return gone(bonus.get()); }))
				result->push_back(bonus);
		for(const auto & bonus : added)
			if(selector(bonus.get()))
				result->push_back(bonus);
		return result;
	}

public:
	explicit Bonuses(CUnitState & source) : source(source) {}
	void bind(const CUnitState & unit) { evaluated = &unit; }
	/// The walked state now equals the source.
	void settle()
	{
		holding = false;
		synced = evaluated->getStateRevision();
	}

	void end(const CSelector & selector)
	{
		ended.push_back(selector);
		std::erase_if(added, [&selector](const auto & bonus) { return selector(bonus.get()); });
		++revision;
	}

	void add(const Bonus & bonus)
	{
		added.push_back(std::make_shared<Bonus>(bonus));
		++revision;
	}

	const Unit * evaluatedUnit() const override { return evaluated; }
	const Unit * completeOwnedFormSource() const override { return &source; }
	void onBattleFormChanged(const CUnitState &) const override {}
	TConstBonusListPtr getAllBonuses(const CSelector & selector, const std::string & cachingStr) const override
	{
		sync();
		const int32_t tree = source.getTreeVersion();
		if(tree != cacheTree || revision != cacheRevision || synced != cacheSynced)
		{
			cachedAll.clear();
			cacheTree = tree;
			cacheRevision = revision;
			cacheSynced = synced;
		}
		if(!cachingStr.empty())
		{
			if(const auto it = cachedAll.find(cachingStr); it != cachedAll.end())
				return it->second;
		}
		auto result = own(selector);
		result->stackBonuses();
		if(!cachingStr.empty())
			cachedAll.emplace(cachingStr, result);
		return result;
	}
	TConstBonusListPtr getUnstackedBonuses(const CSelector & selector) const override { return own(selector); }
	int32_t getTreeVersion() const override
	{
		sync();
		return source.getTreeVersion() + revision;
	}
};

WalkedUnit::WalkedUnit(const Unit & live, bool endable)
	: live(live), plain(live.acquireState()), endable(endable)
{
}

bool WalkedUnit::holdsEndable(const Unit & unit)
{
	static const CSelector ending = CSelector(Bonus::UntilBeingAttacked).Or(CSelector(Bonus::UntilAttack))
		.Or(CSelector(Bonus::UntilOwnAttack)).Or(CSelector(newHorizonsFrozen::isMarker))
		.Or(CSelector(Bonus::UntilTakingIndirectDamage));
	return unit.hasBonus(ending);
}

WalkedUnit::~WalkedUnit() = default;

void WalkedUnit::project()
{
	if(projected)
		return;
	bonuses = std::make_unique<Bonuses>(*plain);
	projected = std::make_unique<CUnitStateDetached>(&live, bonuses.get());
	bonuses->bind(*projected);
	projected->bindStateEnvironmentOf(*plain);
	*projected = *plain;
	bonuses->settle();
}

void WalkedUnit::end(const CSelector & selector)
{
	if((!endable && !projected) || !state().hasBonus(selector))
		return;
	project();
	bonuses->end(selector);
}

void WalkedUnit::remove(const CSelector & selector)
{
	project();
	if(state().hasBonus(selector))
		bonuses->end(selector);
}

void WalkedUnit::add(const Bonus & bonus, bool refresh)
{
	// applyUnitBonusRecord: an effect the unit already holds keeps its value; only its
	// rounds are refreshed, which no blow of the same attack reads.
	if(refresh)
	{
		const bool identified = bonus.hasStatusMetadata() || bonus.abilityDescriptor;
		const bool held = identified
			? state().hasBonus(CSelector([&bonus](const Bonus * held) { return stackEffectRefresh::matchesIdentity(bonus, held); }))
			: state().hasBonus(stackEffectRefresh::legacyCandidateSelector(bonus));
		if(held)
			return;
	}
	project();
	bonuses->add(bonus);
}
}

VCMI_LIB_NAMESPACE_END
