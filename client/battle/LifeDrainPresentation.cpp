/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "LifeDrainPresentation.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/Problem.h"
#include "../../lib/spells/effects/native/LifeDrain.h"

namespace lifeDrainPresentation
{
std::string pairPreview(const CBattleInfoCallback & battle, const CGHeroInstance * hero,
	const CSpell * spell, const battle::Unit * enemy, const battle::Unit * friendly)
{
	if(!hero || !spell || !enemy || !friendly)
		return {};
	spells::BattleCast cast(&battle, hero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&cast);
	if(!mechanics)
		return {};
	spells::Target pair;
	pair.emplace_back(enemy, enemy->getPosition());
	pair.emplace_back(friendly, friendly->getPosition());
	spells::detail::ProblemImpl problem;
	if(!mechanics->canBeCastAt(pair, problem))
		return {};
	std::string result;
	const auto canonical = mechanics->canonicalizeTarget(pair);
	mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		const auto * drain = dynamic_cast<const spells::effects::native::LifeDrain *>(&effect);
		if(!drain)
			return false;
		const auto recipients = drain->transformTarget(mechanics.get(), pair, canonical);
		const auto damage = drain->getHealthChange(mechanics.get(), recipients);
		const auto recovery = drain->getRecoveryChange(mechanics.get(), recipients);
		result = " Enemy loses " + std::to_string(std::max<int64_t>(0, -damage.hpDelta))
			+ " HP; ally recovers " + std::to_string(std::max<int64_t>(0, recovery.hpDelta))
			+ " HP and " + std::to_string(std::max<int64_t>(0, recovery.unitsDelta)) + " creatures.";
		return true;
	});
	return result;
}
}
