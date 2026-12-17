/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementCache.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../IBattleState.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
/// One unit as a cache key sees it: a changed state or bonus tree gives another key.
struct CachedUnitKey
{
	uint32_t id = 0;
	int32_t tree = 0;
	uint64_t revision = 0;

	bool operator==(const CachedUnitKey &) const = default;
};

CachedUnitKey cachedUnitKey(const Unit & unit)
{
	const auto * state = dynamic_cast<const CUnitState *>(&unit);
	return {unit.unitId(), unit.getTreeVersion(), state ? state->getStateRevision() : 0};
}

struct CachedBattleKey
{
	const CBattleInfoCallback * battle = nullptr;
	int32_t round = 0;
	int32_t activation = 0;

	bool operator==(const CachedBattleKey &) const = default;
};

CachedBattleKey cachedBattleKey(const CBattleInfoCallback & battle)
{
	return {&battle, battle.battleGetRound(), battle.getBattle() ? battle.getBattle()->getActivationSerial() : 0};
}

struct CachedPairEntry
{
	CachedBattleKey battle;
	CachedUnitKey attacker;
	CachedUnitKey defender;
	bool ranged = false;
	cache::PairFacts facts;
};

struct CachedUnitEntry
{
	CachedBattleKey battle;
	CachedUnitKey unit;
	cache::UnitFacts facts;
};

struct DescriptionStore
{
	int depth = 0;
	std::vector<CachedPairEntry> pairs;
	std::vector<CachedUnitEntry> units;
};

thread_local DescriptionStore descriptionStore;
}

DescriptionScope::DescriptionScope()
{
	++descriptionStore.depth;
}

DescriptionScope::~DescriptionScope()
{
	if(--descriptionStore.depth == 0)
	{
		descriptionStore.pairs.clear();
		descriptionStore.units.clear();
	}
}

namespace cache
{
PairFacts pair(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, bool ranged,
	const std::function<PairFacts()> & read)
{
	if(descriptionStore.depth == 0)
		return read();
	const auto where = cachedBattleKey(battle);
	const auto first = cachedUnitKey(attacker);
	const auto second = cachedUnitKey(defender);
	for(const auto & entry : descriptionStore.pairs)
		if(entry.ranged == ranged && entry.battle == where && entry.attacker == first && entry.defender == second)
			return entry.facts;
	descriptionStore.pairs.push_back({where, first, second, ranged, read()});
	return descriptionStore.pairs.back().facts;
}

UnitFacts unit(const CBattleInfoCallback & battle, const Unit & unit, const std::function<UnitFacts()> & read)
{
	if(descriptionStore.depth == 0)
		return read();
	const auto where = cachedBattleKey(battle);
	const auto key = cachedUnitKey(unit);
	for(const auto & entry : descriptionStore.units)
		if(entry.battle == where && entry.unit == key)
			return entry.facts;
	descriptionStore.units.push_back({where, key, read()});
	return descriptionStore.units.back().facts;
}
}
}

VCMI_LIB_NAMESPACE_END
