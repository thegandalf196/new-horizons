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
struct UnitKey
{
	uint32_t id = 0;
	int32_t tree = 0;
	uint64_t revision = 0;

	bool operator==(const UnitKey &) const = default;
};

UnitKey unitKey(const Unit & unit)
{
	const auto * state = dynamic_cast<const CUnitState *>(&unit);
	return {unit.unitId(), unit.getTreeVersion(), state ? state->getStateRevision() : 0};
}

struct BattleKey
{
	const CBattleInfoCallback * battle = nullptr;
	int32_t round = 0;
	int32_t activation = 0;

	bool operator==(const BattleKey &) const = default;
};

BattleKey battleKey(const CBattleInfoCallback & battle)
{
	return {&battle, battle.battleGetRound(), battle.getBattle() ? battle.getBattle()->getActivationSerial() : 0};
}

struct PairEntry
{
	BattleKey battle;
	UnitKey attacker;
	UnitKey defender;
	bool ranged = false;
	cache::PairFacts facts;
};

struct UnitEntry
{
	BattleKey battle;
	UnitKey unit;
	cache::UnitFacts facts;
};

struct Store
{
	int depth = 0;
	std::vector<PairEntry> pairs;
	std::vector<UnitEntry> units;
};

thread_local Store store;
}

DescriptionScope::DescriptionScope()
{
	++store.depth;
}

DescriptionScope::~DescriptionScope()
{
	if(--store.depth == 0)
	{
		store.pairs.clear();
		store.units.clear();
	}
}

namespace cache
{
PairFacts pair(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, bool ranged,
	const std::function<PairFacts()> & read)
{
	if(store.depth == 0)
		return read();
	const auto where = battleKey(battle);
	const auto first = unitKey(attacker);
	const auto second = unitKey(defender);
	for(const auto & entry : store.pairs)
		if(entry.ranged == ranged && entry.battle == where && entry.attacker == first && entry.defender == second)
			return entry.facts;
	store.pairs.push_back({where, first, second, ranged, read()});
	return store.pairs.back().facts;
}

UnitFacts unit(const CBattleInfoCallback & battle, const Unit & unit, const std::function<UnitFacts()> & read)
{
	if(store.depth == 0)
		return read();
	const auto where = battleKey(battle);
	const auto key = unitKey(unit);
	for(const auto & entry : store.units)
		if(entry.battle == where && entry.unit == key)
			return entry.facts;
	store.units.push_back({where, key, read()});
	return store.units.back().facts;
}
}
}

VCMI_LIB_NAMESPACE_END
