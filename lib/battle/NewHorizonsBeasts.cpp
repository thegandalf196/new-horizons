/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsBeasts.h"
#include "BeastAbility.h"
#include "CUnitState.h"
#include "Unit.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace hazardousBeasts
{
namespace
{
const std::string DEATH_INCARNATE_STACKING = "new-horizons:hazardous-beasts:death-incarnate";

bool adjacent(const battle::Unit & one, const battle::Unit & other)
{
	for(const auto & hex : other.getSurroundingHexes())
		if(one.coversPos(hex))
			return true;
	return false;
}
}

bool livingBody(const battle::Unit & unit)
{
	return !unit.hasBonusOfType(BonusType::UNDEAD) && !unit.hasBonusOfType(BonusType::NON_LIVING)
		&& !unit.hasBonusOfType(BonusType::MECHANICAL) && !unit.hasBonusOfType(BonusType::SIEGE_WEAPON);
}

bool organic(const battle::Unit & unit)
{
	// The summoned flag, not the summoned slot: it says the stack was not part of an army.
	const auto * state = dynamic_cast<const battle::CUnitState *>(&unit);
	return livingBody(unit) && !unit.isClone() && !(state ? state->summoned : unit.isSummoned());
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

int64_t feast(const battle::Unit & gnolls)
{
	if(!gnolls.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return 0;
	return gnolls.valOfBonuses(BonusType::BEAST_ABILITY, beastAbility::subtypeFor(beastAbility::Ability::CANNIBALISM_FEAST));
}

int64_t feastShare(const battle::Unit & gnolls, const battle::Unit & dead, int64_t deaths)
{
	if(deaths <= 0 || !gnolls.alive() || gnolls.unitId() == dead.unitId() || !organic(dead)
		|| !beastAbility::has(gnolls, beastAbility::Ability::CANNIBALISM) || !adjacent(gnolls, dead))
		return 0;
	return beastAbility::scaled(gnolls, beastAbility::Ability::CANNIBALISM,
		deaths * dead.getMaxHealth() * CANNIBALISM_FEAST_PERMILLE);
}

Bonus feastRecord(const battle::Unit & gnolls, int64_t total)
{
	Bonus record(BonusDuration::ONE_BATTLE, BonusType::BEAST_ABILITY, BonusSource::CREATURE_ABILITY,
		static_cast<int32_t>(std::clamp<int64_t>(total, 0, std::numeric_limits<int32_t>::max())),
		BonusSourceID(gnolls.creatureId()), beastAbility::subtypeFor(beastAbility::Ability::CANNIBALISM_FEAST));
	record.hidden = true;
	return record;
}

int64_t livingStoneKills(const battle::Unit & basilisks, const battle::Unit & target)
{
	// Lethal Secretions adds potency to every Fortress creature; only Basilisks have the ability.
	if(!beastAbility::has(basilisks, beastAbility::Ability::LIVING_STONE))
		return 0;
	const int32_t potency = beastAbility::potency(basilisks, beastAbility::Ability::LIVING_STONE);
	const int64_t health = target.getMaxHealth();
	const int64_t count = target.getCount();
	if(potency <= 0 || health <= 0 || count <= 0 || !basilisks.alive() || !target.alive() || !livingBody(target))
		return 0;
	const int64_t kills = static_cast<int64_t>(basilisks.getCount()) * LIVING_STONE_HEALTH_PER_BASILISK * potency
		/ (100 * health);
	// At least one creature stays, petrified: Living Stone thins a petrified stack, never ends it.
	const int64_t cap = std::min((count * LIVING_STONE_CAP_PERCENT + 99) / 100, count - 1);
	return std::min(kills, cap);
}

int64_t livingStoneHealth(const battle::Unit & target, int64_t kills)
{
	return kills > 0 ? kills * target.getMaxHealth() : 0;
}
}

VCMI_LIB_NAMESPACE_END
