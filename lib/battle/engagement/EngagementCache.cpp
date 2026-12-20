/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementCache.h"

#include "../CBattleInfoCallback.h"
#include "../CObstacleInstance.h"
#include "../CUnitState.h"
#include "../HeroCommand.h"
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

struct CachedBattleEntry
{
	CachedBattleKey battle;
	cache::BattleFacts facts;
};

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

struct CachedMeleePairEntry
{
	CachedBattleKey battle;
	CachedUnitKey attacker;
	CachedUnitKey defender;
	BattleSide side = BattleSide::NONE;
	cache::MeleePairFacts facts;
};

struct DescriptionStore
{
	int depth = 0;
	std::vector<CachedBattleEntry> battles;
	std::vector<CachedPairEntry> pairs;
	std::vector<CachedUnitEntry> units;
	std::vector<CachedMeleePairEntry> meleePairs;
};

thread_local DescriptionStore descriptionStore;

cache::BattleFacts readBattleFacts(const CBattleInfoCallback & battle)
{
	cache::BattleFacts result;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const size_t idx = side == BattleSide::DEFENDER ? 1 : 0;
		for(const auto & order : battle.battleGetHeroOrderStates(side))
		{
			if(order.command == HeroCommand::CHARGE)
				result.hasCharge[idx] = true;
			else if(order.command == HeroCommand::PROTECT)
				result.hasProtect[idx] = true;
			else if(order.command == HeroCommand::BRACE)
				result.hasBrace[idx] = true;
		}
	}
	const auto obstacles = battle.battleGetAllObstacles();
	result.anyPathObstacles = std::ranges::any_of(obstacles,
		[](const auto & obstacle) { return obstacle->triggersEffects() || obstacle->stopsMovement(); });
	const auto units = battle.battleAliveUnits();
	result.anyOverwatch = std::ranges::any_of(units,
		[&battle](const Unit * unit) { return battle.battleOverwatchReady(unit); });
	result.griffinId = CreatureID(CreatureID::decode("core:griffin"));
	result.royalGriffinId = CreatureID(CreatureID::decode("core:royalGriffin"));
	return result;
}
}

DescriptionScope::DescriptionScope()
{
	++descriptionStore.depth;
}

DescriptionScope::~DescriptionScope()
{
	if(--descriptionStore.depth == 0)
	{
		descriptionStore.battles.clear();
		descriptionStore.pairs.clear();
		descriptionStore.units.clear();
		descriptionStore.meleePairs.clear();
	}
}

namespace cache
{
BattleFacts battle(const CBattleInfoCallback & battle)
{
	if(descriptionStore.depth == 0)
		return readBattleFacts(battle);
	const auto where = cachedBattleKey(battle);
	for(const auto & entry : descriptionStore.battles)
		if(entry.battle == where)
			return entry.facts;
	descriptionStore.battles.push_back({where, readBattleFacts(battle)});
	return descriptionStore.battles.back().facts;
}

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

MeleePairFacts meleePair(const CBattleInfoCallback & battle, const Unit & attacker, const Unit & defender, BattleSide side,
	const std::function<MeleePairFacts()> & read)
{
	if(descriptionStore.depth == 0)
		return read();
	const auto where = cachedBattleKey(battle);
	const auto first = cachedUnitKey(attacker);
	const auto second = cachedUnitKey(defender);
	for(const auto & entry : descriptionStore.meleePairs)
		if(entry.side == side && entry.battle == where && entry.attacker == first && entry.defender == second)
			return entry.facts;
	descriptionStore.meleePairs.push_back({where, first, second, side, read()});
	return descriptionStore.meleePairs.back().facts;
}
}
}

VCMI_LIB_NAMESPACE_END
