/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsBeasts.h"
#include "BeastAbility.h"
#include "Unit.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace hazardousBeasts
{
namespace
{
const std::string DEATH_INCARNATE_STACKING = "new-horizons:hazardous-beasts:death-incarnate";
}

int32_t deathIncarnatePermille(const battle::Unit & unit)
{
	if(!unit.mayHaveBonusType(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE))
		return 0;
	return unit.valOfBonuses(Selector::type()(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE)
		.And(CSelector([](const Bonus * bonus) { return bonus->stacking == DEATH_INCARNATE_STACKING; })));
}

std::optional<Bonus> deathIncarnateGain(const battle::Unit & actor, int64_t killed)
{
	if(killed <= 0 || !beastAbility::has(actor, beastAbility::Ability::DEATH_INCARNATE))
		return std::nullopt;
	const int32_t held = deathIncarnatePermille(actor);
	const int64_t wanted = std::min<int64_t>(DEATH_INCARNATE_CAP_PERMILLE,
		held + killed * DEATH_INCARNATE_PERMILLE_PER_KILL);
	if(wanted <= held)
		return std::nullopt;
	Bonus gain(BonusDuration::ONE_BATTLE, BonusType::GENERAL_DAMAGE_PREMY_PERMILLE, BonusSource::CREATURE_ABILITY,
		static_cast<int32_t>(wanted), BonusSourceID(actor.creatureId()));
	// Each gain is a new record carrying the running total; records sharing a stacking tag do
	// not add up, the largest counts, so the stack holds exactly the total earned.
	gain.stacking = DEATH_INCARNATE_STACKING;
	gain.description.appendRawString("Death Incarnate");
	return gain;
}
}

VCMI_LIB_NAMESPACE_END
