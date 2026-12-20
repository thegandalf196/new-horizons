/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MassSpellForecast.h"

#include "CSpellHandler.h"
#include "ISpellMechanics.h"
#include "effects/Effect.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/PossiblePlayerBattleAction.h"
#include "../battle/Unit.h"

VCMI_LIB_NAMESPACE_BEGIN

std::optional<MassSpellForecast> massSpellForecast(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster & caster, spells::Mode mode, BattleSide casterSide)
{
	if(!spell.isDamage() || battle.getCasterAction(&spell, &caster, mode).get() != PossiblePlayerBattleAction::NO_LOCATION)
		return std::nullopt;
	const spells::BattleCast cast(&battle, &caster, mode, &spell);
	const auto mechanics = spell.battleMechanics(&cast);
	if(!mechanics)
		return std::nullopt;
	const spells::Target aim;
	const auto spellTarget = mechanics->canonicalizeTarget(aim);
	MassSpellForecast forecast;
	mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		// One stack at a time, so each change is counted on its own side.
		for(const auto & destination : effect.transformTarget(mechanics.get(), aim, spellTarget))
		{
			if(!destination.unitValue)
				continue;
			const auto change = effect.getHealthChange(mechanics.get(), spells::Target{destination});
			const bool own = destination.unitValue->unitSide() == casterSide;
			(own ? forecast.ownDamage : forecast.enemyDamage) += std::max<int64_t>(0, -change.hpDelta);
			(own ? forecast.ownPerished : forecast.enemyPerished) += std::max<int64_t>(0, -change.unitsDelta);
		}
		return false;
	});
	return forecast;
}

VCMI_LIB_NAMESPACE_END
