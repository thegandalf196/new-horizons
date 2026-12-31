/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemRoundEffects.h"

#include "../CGameHandler.h"

#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/HealingReceipt.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/RedemptionEvent.h"
#include "../../lib/battle/RoundMending.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/entities/hero/HomelandRegalia.h"
#include "../../lib/entities/hero/HeroAttributeScale.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/battle/resistance/DamageClassification.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsPurify.h"

namespace itemRoundEffects
{
namespace
{
void announce(CGameHandler & handler, const CBattleInfoCallback & battle, MetaString line)
{
	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}

/// A stack that has risen carries the effect itself, from no item: no other stack of its side follows.
bool hasRisen(const battle::Unit & unit)
{
	return unit.hasBonus(Selector::type()(BonusType::FIRST_FALLEN_RISES).And(Selector::sourceTypeSel(BonusSource::OTHER)));
}

bool placeIsFree(const CBattleInfoCallback & battle, const battle::Unit & fallen)
{
	return std::ranges::all_of(fallen.getHexes(), [&](const BattleHex & hex)
	{
		return battle.battleGetUnitsIf([&](const battle::Unit * other)
		{
			return other != &fallen && other->isValidTarget(false) && other->coversPos(hex);
		}).empty();
	});
}

void raiseFirstFallen(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side)
{
	const auto units = battle.battleGetUnitsIf([side](const battle::Unit * unit)
	{
		return unit->unitSide() == side && !unit->isSummoned() && !unit->isClone() && !unit->isGhost()
			&& unit->hasBonusOfType(BonusType::FIRST_FALLEN_RISES);
	});
	if(std::ranges::any_of(units, [](const auto * unit) { return hasRisen(*unit); }))
		return;
	const auto fallen = std::ranges::find_if(units, [&battle](const auto * unit)
	{
		return !unit->alive() && placeIsFree(battle, *unit);
	});
	if(fallen == units.end())
		return;
	const auto & unit = **fallen;
	auto state = unit.acquireState();
	const int64_t percent = std::clamp(unit.valOfBonuses(BonusType::FIRST_FALLEN_RISES), 0, 100);
	int64_t health = std::max<int64_t>(1, unit.unitBaseAmount() * percent / 100) * unit.getMaxHealth();
	const auto receipt = state->heal(health, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	if(receipt.healedHealthPoints <= 0)
		return;
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	UnitChanges update(unit.unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	update.healthDelta = receipt.healedHealthPoints;
	changed.changedStacks.push_back(std::move(update));
	handler.sendAndApply(changed);

	SetStackEffect marker;
	marker.battleID = changed.battleID;
	marker.toAdd.emplace_back(unit.unitId(), std::vector<Bonus>{Bonus(BonusDuration::ONE_BATTLE,
		BonusType::FIRST_FALLEN_RISES, BonusSource::OTHER, 0, BonusSourceID())});
	handler.sendAndApply(marker);

	MetaString line;
	line.appendTextID("new-horizons.artifact.firstFallenRises");
	line.replaceNumber(state->getCount());
	line.replaceName(unit.creatureId(), state->getCount());
	announce(handler, battle, std::move(line));
}

/// A share of the largest living stack dies. A stack of one creature is spared.
void payInBlood(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero)
{
	const int64_t percent = std::clamp(hero.valOfBonuses(BonusType::OPENING_BLOOD_PRICE), 0, 100);
	if(percent <= 0)
		return;
	const CStack * largest = nullptr;
	for(const auto * stack : battle.battleGetAllStacks(false))
		if(stack->unitSide() == side && stack->alive() && !stack->isSummoned() && !stack->isClone()
			&& stack->hasBonusOfType(BonusType::LIVING) && (!largest || stack->getCount() > largest->getCount()))
			largest = stack;
	if(!largest || largest->getCount() < 2)
		return;
	const int64_t dying = std::clamp<int64_t>(largest->getCount() * percent / 100, 1, largest->getCount() - 1);
	const battle::DamageContext context{battle::DamageClass::HEALTH_COST, battle::DamageOrigin::OTHER};
	BattleStackAttacked hit;
	hit.attackerID = -1;
	hit.stackAttacked = largest->unitId();
	hit.damageAmount = dying * largest->getMaxHealth();
	CStack::prepareAttacked(hit, handler.getRandomGenerator(), largest->acquireState(), battle::damageKind(context),
		false, false, battle::DamageProvenance::OTHER, nullptr, &context);
	const auto killed = hit.killedAmount;
	StacksInjured injury;
	injury.battleID = battle.getBattle()->getBattleID();
	injury.stacks.push_back(std::move(hit));
	handler.sendAndApply(injury);
	MetaString line;
	line.appendTextID("new-horizons.artifact.bloodPrice");
	line.replaceNumber(killed);
	line.replaceName(largest->creatureId(), killed);
	announce(handler, battle, std::move(line));
}

struct Harm
{
	const battle::Unit * unit = nullptr;
	/// The harmful spell; none for stored Poison.
	SpellID spell;
	int32_t rounds = 0;
};

int32_t longestRounds(const std::vector<Bonus> & effects)
{
	int32_t result = 0;
	for(const auto & effect : effects)
		result = std::max<int32_t>(result, effect.turnsRemain > 0 ? effect.turnsRemain : std::numeric_limits<int32_t>::max());
	return result;
}

/// The harmful effect with the longest time left among the creatures that the side commands.
std::optional<Harm> longestHarm(const CBattleInfoCallback & battle, BattleSide side)
{
	std::optional<Harm> result;
	const auto consider = [&result](const Harm & harm)
	{
		if(harm.rounds > 0 && (!result || harm.rounds > result->rounds))
			result = harm;
	};
	for(const auto * unit : battle.battleGetAllUnits(false))
	{
		if(!unit->alive() || unit->isGhost() || battle.playerToSide(battle.battleGetOwner(unit)) != side)
			continue;
		for(const auto & spell : newHorizonsPurify::eligibleSpellEffectGroups(battle.getBattle()->getMagicRules(), unit))
			consider({unit, spell, longestRounds(newHorizonsPurify::spellEffectGroupBonuses(unit, spell))});
		if(newHorizonsPurify::hasPhysicalPoison(unit))
			consider({unit, SpellID::NONE, unit->acquireState()->physicalPoisonActivationsRemaining});
	}
	return result;
}

int64_t missingHealth(const battle::Unit & unit)
{
	return int64_t{unit.getMaxHealth()} - unit.getFirstHPleft();
}

/// The living stacks of the side that miss Health, the most wounded first.
battle::Units wounded(const CBattleInfoCallback & battle, BattleSide side)
{
	auto result = battle.battleGetUnitsIf([side](const battle::Unit * unit)
	{
		return unit->unitSide() == side && unit->alive() && !unit->isGhost() && !unit->isClone()
			&& unit->hasBonusOfType(BonusType::LIVING) && missingHealth(*unit) > 0;
	});
	std::ranges::stable_sort(result, std::greater(), [](const battle::Unit * unit) { return missingHealth(*unit); });
	return result;
}

/// With EHealLevel::HEAL the fallen do not return; otherwise raisingTextID says how many did.
void mend(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & unit, int64_t health,
	EHealLevel level, const char * mendingTextID, const char * raisingTextID)
{
	auto state = unit.acquireState();
	const auto receipt = state->heal(health, level, EHealPower::PERMANENT);
	if(receipt.healedHealthPoints <= 0)
		return;
	BattleUnitsChanged changed;
	changed.battleID = battle.getBattle()->getBattleID();
	UnitChanges update(unit.unitId(), UnitChanges::EOperation::UPDATE);
	update.data = state->save();
	update.healthDelta = receipt.healedHealthPoints;
	changed.changedStacks.push_back(std::move(update));
	handler.sendAndApply(changed);
	MetaString line;
	line.appendTextID(receipt.resurrectedCount > 0 ? raisingTextID : mendingTextID);
	line.replaceName(unit.creatureId(), unit.getCount());
	line.replaceNumber(receipt.healedHealthPoints);
	if(receipt.resurrectedCount > 0)
		line.replaceNumber(receipt.resurrectedCount);
	announce(handler, battle, std::move(line));
}

void mendMostWounded(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero)
{
	if(const int64_t mending = hero.valOfBonuses(BonusType::ROUND_MENDING); mending > 0)
		if(const auto stacks = wounded(battle, side); !stacks.empty())
			mend(handler, battle, *stacks.front(), mending + heroAttributes::rating(hero, PrimarySkill::SPELL_POWER),
				EHealLevel::HEAL, "new-horizons.artifact.mending", "");
	for(const auto & [unit, health] : roundMending::plan(battle, side, hero))
		mend(handler, battle, *unit, health, battle::livingPermanentHealingLevel(*unit),
			"new-horizons.championClass.fenwalker.mending", "new-horizons.championClass.fenwalker.raising");
}

bool cleanse(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side)
{
	const auto harm = longestHarm(battle, side);
	if(!harm)
		return false;
	const auto battleID = battle.getBattle()->getBattleID();
	MetaString line;
	if(harm->spell.hasValue())
	{
		SetStackEffect removed;
		removed.battleID = battleID;
		removed.toRemove.emplace_back(harm->unit->unitId(), newHorizonsPurify::spellEffectGroupBonuses(harm->unit, harm->spell));
		handler.sendAndApply(removed);
		line.appendTextID("new-horizons.artifact.censerSpell");
		line.replaceName(harm->spell);
	}
	else
	{
		auto state = harm->unit->acquireState();
		if(!newHorizonsPurify::clearPhysicalPoison(state.get()))
			return false;
		BattleUnitsChanged changed;
		changed.battleID = battleID;
		UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		changed.changedStacks.push_back(std::move(update));
		handler.sendAndApply(changed);
		line.appendTextID("new-horizons.artifact.censerPoison");
	}
	line.replaceName(harm->unit->creatureId(), harm->unit->getCount());
	announce(handler, battle, std::move(line));
	return true;
}

Bonus timedMorale(int32_t value, int32_t rounds)
{
	Bonus result(BonusDuration::N_TURNS, BonusType::MORALE, BonusSource::OTHER, value, BonusSourceID());
	result.turnsRemain = static_cast<int16_t>(rounds);
	return result;
}

/// Enemy stacks that have lost half of their creatures lose Morale until the round ends.
void frightenBloodied(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero)
{
	const int32_t morale = hero.valOfBonuses(BonusType::BLOODIED_ENEMY_MORALE);
	if(morale == 0)
		return;
	Bonus fear = timedMorale(morale, 1);
	fear.bonusOwner = hero.getOwner();
	SetStackEffect effect;
	effect.battleID = battle.getBattle()->getBattleID();
	for(const auto * stack : battle.battleGetAllStacks(false))
		if(stack->unitSide() != side && stack->alive() && !stack->isSummoned() && !stack->isClone()
			&& !stack->hasBonusOfType(BonusType::SIEGE_WEAPON) && int64_t{stack->getCount()} * 2 <= stack->unitBaseAmount())
			effect.toAdd.emplace_back(stack->unitId(), std::vector<Bonus>{fear});
	if(!effect.toAdd.empty())
		handler.sendAndApply(effect);
}

/// The first own stack that falls gives the others Morale, once in a battle.
void encourageSurvivors(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero)
{
	const auto item = hero.getFirstBonus(Selector::type()(BonusType::FIRST_LOSS_MORALE));
	if(!item)
		return;
	static const CSelector received = Selector::type()(BonusType::FIRST_LOSS_MORALE).And(Selector::sourceTypeSel(BonusSource::OTHER));
	const auto own = battle.battleGetUnitsIf([side](const battle::Unit * unit)
	{
		return unit->unitSide() == side && !unit->isSummoned() && !unit->isClone() && !unit->isGhost()
			&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON);
	});
	if(std::ranges::none_of(own, [](const auto * unit) { return !unit->alive(); })
		|| std::ranges::any_of(own, [](const auto * unit) { return unit->hasBonus(received); }))
		return;
	SetStackEffect effect;
	effect.battleID = battle.getBattle()->getBattleID();
	const Bonus marker(BonusDuration::ONE_BATTLE, BonusType::FIRST_LOSS_MORALE, BonusSource::OTHER, 0, BonusSourceID());
	for(const auto * unit : own)
		if(unit->alive())
			effect.toAdd.emplace_back(unit->unitId(), std::vector<Bonus>{marker,
				timedMorale(item->val, item->parameters ? item->parameters->toNumber() : 1)});
	if(effect.toAdd.empty())
		return;
	handler.sendAndApply(effect);
	MetaString line;
	line.appendTextID("new-horizons.artifact.beadsMorale");
	line.replaceNumber(item->val);
	announce(handler, battle, std::move(line));
}

/// Spells that strike a second time. The marker stays with no damage: it also says that the echo is spent.
void echoSpells(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	static const CSelector waiting = Selector::type()(BonusType::SPELL_ECHO).And(Selector::sourceTypeSel(BonusSource::OTHER))
		.And(CSelector([](const Bonus * bonus) { return bonus->val > 0; }));
	for(const auto * stack : battle.battleGetAllStacks(true))
	{
		const auto echo = stack->getFirstBonus(waiting);
		if(!echo)
			continue;
		Bonus done(*echo);
		done.val = 0;
		SetStackEffect consume;
		consume.battleID = battle.getBattle()->getBattleID();
		consume.toRemove.emplace_back(stack->unitId(), std::vector<Bonus>{*echo});
		consume.toAdd.emplace_back(stack->unitId(), std::vector<Bonus>{done});
		const int64_t damage = echo->val;
		handler.sendAndApply(consume);
		if(!stack->alive())
			continue;
		const battle::DamageContext context{battle::DamageClass::MAGICAL, battle::DamageOrigin::PERIODIC};
		BattleStackAttacked hit;
		hit.attackerID = -1;
		hit.stackAttacked = stack->unitId();
		hit.damageAmount = damage;
		CStack::prepareAttacked(hit, handler.getRandomGenerator(), stack->acquireState(), battle::damageKind(context),
			false, false, battle::DamageProvenance::OTHER, nullptr, &context);
		const auto dealt = hit.damageAmount;
		StacksInjured injury;
		injury.battleID = consume.battleID;
		injury.stacks.push_back(std::move(hit));
		battle::RedemptionEvent redemption;
		redemption.record(battle, injury.stacks);
		handler.sendAndApply(injury);
		redemption.complete(battle, *handler.spellcastEnvironment());
		MetaString line;
		line.appendTextID("new-horizons.artifact.spellEcho");
		line.replaceNumber(dealt);
		line.replaceName(stack->creatureId(), stack->getCount());
		announce(handler, battle, std::move(line));
	}
}
}

void beginRound(CGameHandler & handler, const CBattleInfoCallback & battle, bool firstRound)
{
	echoSpells(handler, battle);
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		raiseFirstFallen(handler, battle, side);
		const auto * hero = battle.battleGetFightingHero(side);
		if(!hero)
			continue;
		if(firstRound)
			payInBlood(handler, battle, side, *hero);
		frightenBloodied(handler, battle, side, *hero);
		encourageSurvivors(handler, battle, side, *hero);
		mendMostWounded(handler, battle, side, *hero);
		for(int32_t left = hero->valOfBonuses(BonusType::ROUND_CLEANSE); left > 0; --left)
			if(!cleanse(handler, battle, side))
				break;
	}
}

void guardAfterFlanking(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit & attacker)
{
	if(!attacker.alive())
		return;
	SetStackEffect guard;
	guard.battleID = battle.getBattle()->getBattleID();
	guard.toAdd.emplace_back(attacker.unitId(), homelandRegalia::flankingResistance());
	handler.sendAndApply(guard);
}

void rememberElement(CGameHandler & handler, const CGHeroInstance & hero, const CSpell & spell)
{
	const int32_t percent = hero.valOfBonuses(BonusType::CHANGED_ELEMENT_DAMAGE);
	const auto last = spell.getDamageElement();
	if(percent <= 0 || last == SpellDamageElement::NONE)
		return;
	const BonusSourceID source(BonusCustomSource::changedElement);
	RemoveBonus earlier(GiveBonus::ETarget::OBJECT);
	earlier.whoID = hero.id;
	earlier.source = BonusSource::OTHER;
	earlier.id = source;
	// One pack removes one bonus, and an earlier spell left one for each other element.
	for(auto left = hero.getBonuses(Selector::source(BonusSource::OTHER, source))->size(); left > 0; --left)
		handler.sendAndApply(earlier);
	for(const auto element : {SpellDamageElement::AIR, SpellDamageElement::FIRE, SpellDamageElement::WATER, SpellDamageElement::EARTH})
	{
		if(element == last)
			continue;
		GiveBonus next(GiveBonus::ETarget::OBJECT, hero.id, Bonus(BonusDuration::ONE_BATTLE, BonusType::ELEMENTAL_SPELL_DAMAGE,
			BonusSource::OTHER, percent, source, BonusSubtypeID(BonusCustomSubtype(static_cast<int32_t>(element)))));
		handler.giveHeroBonus(&next);
	}
}
}
