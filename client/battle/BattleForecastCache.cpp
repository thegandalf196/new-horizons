/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleForecastCache.h"

#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/gameState/CGameState.h"

namespace
{
namespace ForecastEngagement = battle::engagement;
using ForecastKey = std::vector<int64_t>;

struct RememberedForecast
{
	std::optional<uint64_t> changes;
	ForecastKey key;
	ForecastEngagement::Forecast forecast;
};

int64_t forecastsComputed = 0;

/// The viewing player and the battle: the rest of a key is what the caller asks about.
ForecastKey forecastKeyFor(const CPlayerBattleCallback & battle)
{
	return {battle.getPlayerID().value_or(PlayerColor::CANNOT_DETERMINE).getNum(), battle.getBattle()->getBattleID().getNum()};
}

template<typename Compute>
ForecastEngagement::Forecast rememberedForecast(RememberedForecast & slot, ForecastKey key, const Compute & compute)
{
	// Read before computing: a change made meanwhile leaves this value behind it.
	const auto changes = CGameState::stateChanges();
	if(slot.changes == changes && slot.key == key)
		return slot.forecast;
	++forecastsComputed;
	slot.changes.reset();
	slot.forecast = compute();
	slot.key = std::move(key);
	slot.changes = changes;
	return slot.forecast;
}
}

ForecastEngagement::Forecast battleForecastCache::melee(const CPlayerBattleCallback & battle, const BattleAttackInfo & hit, BattleHex aim)
{
	static RememberedForecast slot;
	auto key = forecastKeyFor(battle);
	key.insert(key.end(), {hit.attacker->unitId(), hit.defender->unitId(), hit.attackerPos.toInt(), hit.defenderPos.toInt(),
		aim.toInt(), hit.chargeDistance, hit.voluntaryTravelDistance, hit.defenderVoluntaryTravelDistance,
		hit.voluntaryFlightDistance, hit.sampledBaseDamage, hit.shooting, hit.physicalDamage, hit.magicShot,
		hit.ordinaryAttackIndex, hit.dreadCavalryDamagePercent, hit.archeryRangedDamageMultiplierPercent,
		hit.enchantedDamagePercent});
	return rememberedForecast(slot, std::move(key), [&] { return ForecastEngagement::estimateMelee(battle, hit, aim); });
}

ForecastEngagement::Forecast battleForecastCache::volley(const CPlayerBattleCallback & battle, const battle::Unit & shooter,
	const battle::Unit & target, int enchantedPercent)
{
	static RememberedForecast slot;
	auto key = forecastKeyFor(battle);
	key.insert(key.end(), {shooter.unitId(), target.unitId(), enchantedPercent});
	return rememberedForecast(slot, std::move(key), [&] { return ForecastEngagement::estimateVolley(battle, shooter, target, enchantedPercent); });
}

ForecastEngagement::Forecast battleForecastCache::skirmish(const CPlayerBattleCallback & battle, const battle::Unit & shooter,
	const battle::Unit & target, const ForecastEngagement::Leg & leg, int enchantedPercent)
{
	static RememberedForecast slot;
	auto key = forecastKeyFor(battle);
	key.insert(key.end(), {shooter.unitId(), target.unitId(), enchantedPercent, leg.from.toInt(), leg.distance, leg.voluntaryFlight,
		leg.aim.toInt(), leg.returns, static_cast<int64_t>(leg.path.size()), static_cast<int64_t>(leg.hazards.size())});
	for(const auto & hex : leg.path)
		key.push_back(hex.toInt());
	for(const auto & hazard : leg.hazards)
		key.insert(key.end(), {hazard.obstacle, hazard.step, hazard.stops ? 1 : 0});
	return rememberedForecast(slot, std::move(key), [&] { return ForecastEngagement::estimateSkirmish(battle, shooter, target, leg, enchantedPercent); });
}

int64_t battleForecastCache::computed()
{
	return forecastsComputed;
}
