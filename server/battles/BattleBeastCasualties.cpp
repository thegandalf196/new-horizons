/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleBeastCasualties.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/BeastAbility.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"

namespace battleBeastCasualties
{
namespace
{
bool anyBeastWatching(const BattleInfo & battle)
{
	return !battle.battleGetUnitsIf([](const battle::Unit * unit)
	{
		return unit->alive() && (beastAbility::has(*unit, beastAbility::Ability::CANNIBALISM)
			|| hazardousBeasts::infestingStacks(*unit) > 0);
	}).empty();
}

void watchDeaths(const CGameState & state, BattleID battleID, const std::vector<BattleStackAttacked> & hits,
	std::vector<Watched> & into)
{
	const auto * battle = state.getBattle(battleID);
	if(!battle || hits.empty() || !anyBeastWatching(*battle))
		return;
	for(const auto & hit : hits)
	{
		const auto * unit = battle->battleGetStackByID(hit.stackAttacked, false);
		if(!unit || !unit->alive())
			continue;
		if(std::none_of(into.begin(), into.end(), [&hit](const Watched & w) { return w.unit == hit.stackAttacked; }))
			into.push_back({battleID, hit.stackAttacked, unit->getCount(), hazardousBeasts::infestingStacks(*unit),
				hazardousBeasts::broodType(*unit)});
	}
}

void recordParasites(CGameHandler & handler, const BattleInfo & battle, const std::vector<Watched> & watched)
{
	SetStackEffect pools;
	pools.battleID = watched.front().battle;
	for(const auto & entry : watched)
	{
		const auto * dead = battle.battleGetStackByID(entry.unit, false);
		if(!dead || entry.infesting <= 0 || !entry.flies.hasValue())
			continue;
		const int64_t deaths = entry.countBefore - (dead->alive() ? dead->getCount() : 0);
		const int64_t share = hazardousBeasts::parasitePoolShare(dead->getMaxHealth(), deaths, entry.infesting);
		if(share <= 0)
			continue;
		const int64_t held = hazardousBeasts::parasitePool(*dead);
		if(auto earlier = hazardousBeasts::parasitePoolRecords(*dead); !earlier.empty())
			pools.toRemove.push_back({entry.unit, std::move(earlier)});
		pools.toAdd.push_back({entry.unit, {hazardousBeasts::parasitePoolRecord(*dead, held + share, entry.flies)}});
	}
	if(!pools.toAdd.empty())
		handler.sendAndApply(pools);
}
}

std::vector<Watched> watch(const CGameState & state, const CPackForClient & pack)
{
	std::vector<Watched> result;
	if(const auto * attack = dynamic_cast<const BattleAttack *>(&pack))
		watchDeaths(state, attack->battleID, attack->bsa, result);
	else if(const auto * injured = dynamic_cast<const StacksInjured *>(&pack))
		watchDeaths(state, injured->battleID, injured->stacks, result);
	return result;
}

void record(CGameHandler & handler, const std::vector<Watched> & watched)
{
	if(watched.empty())
		return;
	const auto * battle = handler.gameState().getBattle(watched.front().battle);
	if(!battle)
		return;
	std::map<uint32_t, int64_t> eaten;
	for(const auto & entry : watched)
	{
		const auto * dead = battle->battleGetStackByID(entry.unit, false);
		if(!dead)
			continue;
		const int64_t deaths = entry.countBefore - (dead->alive() ? dead->getCount() : 0);
		if(deaths <= 0)
			continue;
		for(const auto * gnolls : battle->battleGetUnitsIf([](const battle::Unit * unit) { return unit->alive(); }))
			if(const auto share = hazardousBeasts::feastShare(*gnolls, *dead, deaths); share > 0)
				eaten[gnolls->unitId()] += share;
	}
	recordParasites(handler, *battle, watched);
	if(eaten.empty())
		return;
	SetStackEffect feasts;
	feasts.battleID = watched.front().battle;
	for(const auto & [id, share] : eaten)
	{
		const auto * gnolls = battle->battleGetUnitByID(id);
		const auto held = hazardousBeasts::feast(*gnolls);
		if(held > 0)
			feasts.toRemove.push_back({id, {hazardousBeasts::feastRecord(*gnolls, held)}});
		feasts.toAdd.push_back({id, {hazardousBeasts::feastRecord(*gnolls, held + share)}});
	}
	handler.sendAndApply(feasts);
}
}
