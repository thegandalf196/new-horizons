/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsBeasts.h"
#include "BeastAbility.h"
#include "BattleAttackInfo.h"
#include "CBattleInfoCallback.h"
#include "CUnitState.h"
#include "Unit.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"
#include "../CCreatureHandler.h"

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

int64_t recorded(const battle::Unit & unit, beastAbility::Ability record)
{
	if(!unit.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return 0;
	return unit.valOfBonuses(BonusType::BEAST_ABILITY, beastAbility::subtypeFor(record));
}

/// A hidden battle-long BEAST_ABILITY record. Records are not abilities: nothing reads their
/// potency, only their value.
Bonus hiddenRecord(const battle::Unit & unit, beastAbility::Ability record, int64_t value)
{
	Bonus result(BonusDuration::ONE_BATTLE, BonusType::BEAST_ABILITY, BonusSource::CREATURE_ABILITY,
		static_cast<int32_t>(std::clamp<int64_t>(value, 0, std::numeric_limits<int32_t>::max())),
		BonusSourceID(unit.creatureId()), beastAbility::subtypeFor(record));
	result.hidden = true;
	return result;
}

bool armyUnit(const battle::Unit & unit)
{
	const auto * state = dynamic_cast<const battle::CUnitState *>(&unit);
	return !unit.isClone() && !(state ? state->summoned : unit.isSummoned());
}
}

bool isRecord(const Bonus & bonus)
{
	return bonus.type == BonusType::BEAST_ABILITY && bonus.hidden && bonus.source == BonusSource::CREATURE_ABILITY
		&& bonus.duration == BonusDuration::ONE_BATTLE;
}

bool sameRecord(const Bonus & selected, const Bonus & candidate)
{
	return isRecord(selected) && isRecord(candidate) && selected.subtype == candidate.subtype
		&& selected.stacking == candidate.stacking;
}

bool livingBody(const battle::Unit & unit)
{
	return !unit.hasBonusOfType(BonusType::UNDEAD) && !unit.hasBonusOfType(BonusType::NON_LIVING)
		&& !unit.hasBonusOfType(BonusType::MECHANICAL) && !unit.hasBonusOfType(BonusType::SIEGE_WEAPON);
}

bool organic(const battle::Unit & unit)
{
	return livingBody(unit) && armyUnit(unit);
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
	// Its card names the ability and shows its icon; the running total is in the battle log.
	gain.description.appendRawString("{Death Incarnate}\nThe death stare's kills have raised this stack's damage for the rest of the battle.");
	gain.customIconPath = ImagePath::builtin("NH_ability_death_incarnate.png");
	return gain;
}

bool devourable(const CBattleInfoCallback & battle, const battle::Unit & corpse)
{
	if(!corpse.isDead() || corpse.isGhost() || corpse.getPhantomInitialIntegrity() > 0 || !organic(corpse))
		return false;
	// A body under a standing unit cannot be reached; the cursor picks the living one.
	for(const auto & hex : corpse.getHexes())
		if(!battle.battleGetUnitsIf([&hex](const battle::Unit * other) { return other->alive() && other->coversPos(hex); }).empty())
			return false;
	return true;
}

int64_t devourHealth(const battle::Unit & gnolls, const battle::Unit & corpse)
{
	if(!beastAbility::has(gnolls, beastAbility::Ability::CANNIBALISM))
		return 0;
	return beastAbility::scaled(gnolls, beastAbility::Ability::CANNIBALISM,
		static_cast<int64_t>(corpse.unitBaseAmount()) * corpse.getMaxHealth() * DEVOUR_PERMILLE) / 1000;
}

DevourGain devourGain(const battle::Unit & gnolls, const battle::Unit & corpse)
{
	if(!gnolls.alive() || !armyUnit(gnolls) || gnolls.unitId() == corpse.unitId())
		return {};
	int64_t amount = devourHealth(gnolls, corpse);
	if(amount <= 0)
		return {};
	auto copy = gnolls.acquireState();
	const auto healed = copy->heal(amount, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	return {healed.healedHealthPoints, healed.resurrectedCount};
}

int64_t hunger(const battle::Unit & gnolls)
{
	if(!gnolls.alive())
		return 0;
	int64_t amount = static_cast<int64_t>(std::max(gnolls.unitBaseAmount(), gnolls.getCount())) * gnolls.getMaxHealth();
	auto copy = gnolls.acquireState();
	return copy->heal(amount, EHealLevel::RESURRECT, EHealPower::PERMANENT).healedHealthPoints;
}

bool laysEggs(const battle::Unit & wyverns)
{
	return wyverns.alive() && armyUnit(wyverns) && beastAbility::has(wyverns, beastAbility::Ability::OVIPOSITION);
}

bool clutchPending(const battle::Unit & wyverns)
{
	return recorded(wyverns, beastAbility::Ability::OVIPOSITION_CLUTCH) > 0;
}

int64_t hatched(const battle::Unit & wyverns)
{
	return recorded(wyverns, beastAbility::Ability::OVIPOSITION_HATCHED);
}

static int64_t hatchLimitFrom(const battle::Unit & wyverns, int64_t startingNumber)
{
	return beastAbility::scaled(wyverns, beastAbility::Ability::OVIPOSITION, startingNumber * OVIPOSITION_CAP_PERCENT) / 100;
}

int64_t hatchLimit(const battle::Unit & wyverns)
{
	return hatchLimitFrom(wyverns, wyverns.unitBaseAmount());
}

int64_t smallestBreedingStack(const battle::Unit & wyverns)
{
	int64_t number = 1;
	while(number < 100 && hatchLimitFrom(wyverns, number) < 1)
		++number;
	return number;
}

int64_t hatchCount(const battle::Unit & wyverns)
{
	if(!laysEggs(wyverns))
		return 0;
	const int64_t room = hatchLimit(wyverns) - hatched(wyverns);
	const int64_t growth = std::max<int64_t>(1, beastAbility::scaled(wyverns, beastAbility::Ability::OVIPOSITION,
		static_cast<int64_t>(wyverns.getCount()) * OVIPOSITION_HATCH_PERCENT) / 100);
	return std::clamp<int64_t>(growth, 0, std::max<int64_t>(0, room));
}

std::optional<uint32_t> broodKey(const battle::Unit & unit, beastAbility::Ability marker)
{
	if(!unit.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return std::nullopt;
	const auto record = unit.getBonus(Selector::typeSubtype(BonusType::BEAST_ABILITY, beastAbility::subtypeFor(marker)));
	if(!record)
		return std::nullopt;
	return static_cast<uint32_t>(record->val);
}

Bonus clutchRecord(const battle::Unit & wyverns)
{
	return hiddenRecord(wyverns, beastAbility::Ability::OVIPOSITION_CLUTCH, 1);
}

Bonus hatchedRecord(const battle::Unit & wyverns, int64_t total)
{
	return hiddenRecord(wyverns, beastAbility::Ability::OVIPOSITION_HATCHED, total);
}

Bonus broodRecord(const battle::Unit & brood, beastAbility::Ability marker, uint32_t key)
{
	return hiddenRecord(brood, marker, key);
}

namespace
{
const std::string PARASITISM_STACKING = "new-horizons:hazardous-beasts:parasitism:";

bool infests(const battle::Unit & flies, const battle::Unit & target)
{
	return flies.alive() && armyUnit(flies) && beastAbility::has(flies, beastAbility::Ability::PARASITISM)
		&& target.alive() && organic(target) && flies.unitSide() != target.unitSide();
}

CSelector infestationSelector()
{
	return Selector::typeSubtype(BonusType::BEAST_ABILITY, beastAbility::subtypeFor(beastAbility::Ability::PARASITISM_INFESTATION))
		.Or(Selector::typeSubtype(BonusType::BEAST_ABILITY, beastAbility::subtypeFor(beastAbility::Ability::PARASITISM_LEECH)));
}
}

Infestation infestationOutcome(const battle::Unit & flies, const battle::Unit & target, bool shooting, int64_t damage)
{
	if(shooting || damage <= 0 || !infests(flies, target))
		return Infestation::NONE;
	const std::string tag = PARASITISM_STACKING + std::to_string(flies.unitId());
	std::set<std::string> others;
	for(const auto & held : infestationRecords(target))
	{
		if(held.stacking == tag)
			return Infestation::REFRESHED;
		others.insert(held.stacking);
	}
	return static_cast<int>(others.size()) >= PARASITISM_MAX_STACKS ? Infestation::REFUSED : Infestation::NEW;
}

newHorizonsOrdinaryStrike::EffectPlan infestation(const BattleAttackInfo & attack, int64_t damage)
{
	newHorizonsOrdinaryStrike::EffectPlan plan;
	if(!attack.attacker || !attack.defender)
		return plan;
	const auto outcome = infestationOutcome(*attack.attacker, *attack.defender, attack.shooting, damage);
	if(outcome != Infestation::NEW && outcome != Infestation::REFRESHED)
		return plan;
	const auto & flies = *attack.attacker;
	const auto & target = *attack.defender;
	plan.target = target.unitId();
	const std::string tag = PARASITISM_STACKING + std::to_string(flies.unitId());
	for(const auto & held : infestationRecords(target))
		if(held.stacking == tag)
			plan.remove.push_back(held);
	auto record = hiddenRecord(target, beastAbility::Ability::PARASITISM_INFESTATION, flies.getCount());
	record.sid = BonusSourceID(flies.creatureId());
	record.stacking = tag;
	plan.add.push_back(record);
	if(beastAbility::has(flies, beastAbility::Ability::LEECHING_PARASITES))
	{
		auto leech = record;
		leech.subtype = beastAbility::subtypeFor(beastAbility::Ability::PARASITISM_LEECH);
		plan.add.push_back(leech);
	}
	return plan;
}

std::vector<Bonus> infestationRecords(const battle::Unit & unit)
{
	std::vector<Bonus> result;
	if(!unit.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return result;
	for(const auto held = unit.getBonuses(infestationSelector()); const auto & bonus : *held)
		result.push_back(*bonus);
	return result;
}

int infestingStacks(const battle::Unit & unit)
{
	std::set<std::string> stacks;
	for(const auto & record : infestationRecords(unit))
		stacks.insert(record.stacking);
	return static_cast<int>(stacks.size());
}

int64_t parasitePoolShare(int64_t creatureHealth, int64_t deaths, int stacks)
{
	return deaths > 0 && stacks > 0 ? deaths * creatureHealth * PARASITISM_POOL_PERMILLE * stacks : 0;
}

int64_t parasitePool(const battle::Unit & unit)
{
	return recorded(unit, beastAbility::Ability::PARASITISM_POOL);
}

std::vector<Bonus> parasitePoolRecords(const battle::Unit & unit)
{
	std::vector<Bonus> result;
	if(!unit.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return result;
	const auto held = unit.getBonuses(Selector::typeSubtype(BonusType::BEAST_ABILITY,
		beastAbility::subtypeFor(beastAbility::Ability::PARASITISM_POOL)));
	for(const auto & bonus : *held)
		result.push_back(*bonus);
	return result;
}

CreatureID betterBrood(CreatureID one, CreatureID other)
{
	const auto * candidate = other.hasValue() ? other.toCreature() : nullptr;
	const auto * current = one.hasValue() ? one.toCreature() : nullptr;
	if(candidate && (!current || candidate->getLevel() > current->getLevel()
		|| (candidate->getLevel() == current->getLevel() && other.getNum() > one.getNum())))
		return other;
	return one;
}

CreatureID broodType(const battle::Unit & unit)
{
	CreatureID best;
	for(const auto & record : infestationRecords(unit))
		best = betterBrood(best, record.sid.as<CreatureID>());
	return best;
}

Bonus parasitePoolRecord(const battle::Unit & unit, int64_t total, CreatureID flies)
{
	auto record = hiddenRecord(unit, beastAbility::Ability::PARASITISM_POOL, total);
	record.sid = BonusSourceID(flies);
	return record;
}

int64_t leechingDamage(const battle::Unit & unit)
{
	if(!unit.alive() || !unit.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return 0;
	const int64_t flies = recorded(unit, beastAbility::Ability::PARASITISM_LEECH);
	return std::min<int64_t>(flies, unit.getAvailableHealth() * LEECHING_CAP_PERCENT / 100);
}

bool tailShed(const battle::Unit & lizardmen)
{
	const auto * state = dynamic_cast<const battle::CUnitState *>(&lizardmen);
	return state && state->caudalAutotomyActivationSerial >= 0;
}

bool naturalVenom(const battle::Unit & poisoner)
{
	return beastAbility::has(poisoner, beastAbility::Ability::NATURAL_VENOM);
}

int32_t poisonPercent(const battle::Unit & poisoner)
{
	const int32_t natural = naturalVenom(poisoner) ? NATURAL_VENOM_PERCENT : 100;
	return poisoner.mayHaveBonusType(BonusType::POISON_DAMAGE)
		? std::max(0, natural + poisoner.valOfBonuses(BonusType::POISON_DAMAGE)) : natural;
}

int64_t withNaturalVenom(const battle::Unit & poisoner, int64_t value)
{
	return value * poisonPercent(poisoner) / 100;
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
