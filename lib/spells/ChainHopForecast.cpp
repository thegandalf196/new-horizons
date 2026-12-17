/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ChainHopForecast.h"

#include "effects/Effect.h"
#include "../battle/Unit.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace spells
{
std::optional<std::vector<ChainHop>> chainHopForecast(const Mechanics & mechanics, const Target & aim)
{
	std::optional<std::vector<ChainHop>> result;
	const auto canonicalTarget = mechanics.canonicalizeTarget(aim);
	mechanics.forEachEffect([&](const effects::Effect & effect)
	{
		if(effect.name != "directDamage" || effect.indirect)
			return false;
		result.emplace();
		const auto effectTarget = effect.transformTarget(&mechanics, aim, canonicalTarget);
		Target prefix;
		prefix.reserve(effectTarget.size());
		int64_t previousDamage = 0;
		int64_t previousKills = 0;
		for(size_t index = 0; index < effectTarget.size(); ++index)
		{
			const auto & destination = effectTarget[index];
			prefix.push_back(destination);
			const auto value = effect.getHealthChange(&mechanics, prefix);
			const int64_t damage = std::max<int64_t>(0, -value.hpDelta);
			const int64_t kills = std::max<int64_t>(0, -value.unitsDelta);
			if(destination.unitValue && destination.unitValue->alive())
				result->push_back({destination.unitValue, static_cast<int32_t>(index + 1),
					std::max<int64_t>(0, damage - previousDamage), std::max<int64_t>(0, kills - previousKills)});
			previousDamage = damage;
			previousKills = kills;
		}
		return true;
	});
	return result;
}
}

VCMI_LIB_NAMESPACE_END
