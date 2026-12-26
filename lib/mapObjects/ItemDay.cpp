/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemDay.h"

#include "CGHeroInstance.h"
#include "MiscObjects.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusParameters.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../pathfinder/NewHorizonsMovementBonuses.h"
#include "../spells/NewHorizonsMagic.h"

namespace newHorizonsItemDay
{
namespace
{
bool comesFrom(const Bonus & bonus, ArtifactID item)
{
	return bonus.source == BonusSource::ARTIFACT && bonus.sid == BonusSourceID(item);
}

int32_t dailyLimit(const CGHeroInstance & hero, const TConstBonusListPtr & land, const TConstBonusListPtr & sea, bool atSea)
{
	const auto limits = newHorizonsMovement::dailyMovementLimits(hero, land, sea, 0);
	return atSea ? limits.sea.limit : limits.land.limit;
}

void scale(ItemDay & record, int64_t part, int64_t whole)
{
	for(auto & [item, given] : record.given)
		given = static_cast<int32_t>(given * part / whole);
	std::erase_if(record.given, [](const auto & entry) { return entry.second <= 0; });
}

void addWithParts(std::set<ArtifactID> & result, const CArtifactInstance & item)
{
	result.insert(item.getTypeId());
	for(const auto & part : item.getPartsInfo())
		result.insert(part.getArtifact()->getTypeId());
}

bool sailing(const CGHeroInstance & hero)
{
	return hero.inBoat() && hero.getBoat()->layer == EPathfindingLayer::SAIL;
}

bool changesMovement(const CGHeroInstance & hero)
{
	return !hero.inBoat() || sailing(hero);
}

/// The worn item in the slot and the parts it is made of.
std::set<ArtifactID> itemsIn(const CGHeroInstance & hero, ArtifactPosition slot)
{
	std::set<ArtifactID> result;
	const auto * place = hero.getSlot(slot);
	const auto * item = place && !place->locked ? place->getArt() : nullptr;
	if(!item)
		return result;
	addWithParts(result, *item);
	// A second copy that stays on keeps the effect.
	for(const auto & [other, info] : hero.artifactsWorn)
		if(other != slot && !info.locked && info.getArt())
			result.erase(info.getArt()->getTypeId());
	return result;
}
}

std::map<ArtifactID, int32_t> added(const CGHeroInstance & hero, bool sea)
{
	std::map<ArtifactID, int32_t> result;
	if(!hero.usesNewHorizonsMovement())
		return result;
	const TConstBonusListPtr landBonuses = hero.getBonusesOfType(BonusType::MOVEMENT, BonusCustomSubtype::heroMovementLand);
	const TConstBonusListPtr seaBonuses = hero.getBonusesOfType(BonusType::MOVEMENT, BonusCustomSubtype::heroMovementSea);
	const auto & bonuses = sea ? seaBonuses : landBonuses;
	for(const auto & bonus : *bonuses)
		if(bonus->source == BonusSource::ARTIFACT)
			result.emplace(bonus->sid.as<ArtifactID>(), 0);
	if(result.empty())
		return result;
	const int32_t whole = dailyLimit(hero, landBonuses, seaBonuses, sea);
	for(auto & [item, amount] : result)
	{
		const auto without = std::make_shared<BonusList>();
		for(const auto & bonus : *bonuses)
			if(!comesFrom(*bonus, item))
				without->push_back(bonus);
		amount = whole - (sea ? dailyLimit(hero, landBonuses, without, sea) : dailyLimit(hero, without, seaBonuses, sea));
	}
	std::erase_if(result, [](const auto & entry) { return entry.second <= 0; });
	return result;
}

ItemDay recordOfDay(const CGHeroInstance & hero)
{
	ItemDay result;
	result.sea = sailing(hero);
	// An airship has its own daily Movement, which no item changes.
	if(changesMovement(hero))
		result.given = added(hero, result.sea);
	return result;
}

void recordRefill(CGHeroInstance & hero)
{
	if(!hero.usesNewHorizonsMovement())
		return;
	auto worn = hero.getItemDay().worn;
	auto record = recordOfDay(hero);
	record.worn = std::move(worn);
	if(!record.given.empty())
	{
		const int32_t limit = hero.movementPointsLimit();
		// Movement above the limit, such as that carried over from yesterday, is not the items'.
		if(limit > 0)
			scale(record, std::min(hero.movementPointsRemaining(), limit), limit);
	}
	hero.recordItemDay(std::move(record));
}

void beginDay(CGHeroInstance & hero)
{
	if(!hero.usesNewHorizonsMovement())
		return;
	ItemDay dawn;
	dawn.worn = wornItems(hero);
	hero.recordItemDay(std::move(dawn));
	recordRefill(hero);
}

std::set<ArtifactID> wornItems(const CGHeroInstance & hero)
{
	std::set<ArtifactID> result;
	for(const auto & [slot, info] : hero.artifactsWorn)
		if(!info.locked && info.getArt())
			addWithParts(result, *info.getArt());
	return result;
}

bool beginsTomorrow(const CGHeroInstance & hero, ArtifactID item)
{
	return hero.usesNewHorizonsMovement() && !hero.wasWornAtDawn(item) && wornItems(hero).contains(item);
}

int32_t mapEffect(const CGHeroInstance & hero, BonusType type)
{
	int32_t result = 0;
	const TConstBonusListPtr bonuses = hero.getBonusesOfType(type);
	for(const auto & bonus : *bonuses)
		if(bonus->source != BonusSource::ARTIFACT || !beginsTomorrow(hero, bonus->sid.as<ArtifactID>()))
			result += bonus->val;
	return result;
}

int64_t joiningPrice(const CGHeroInstance & hero, int64_t fullPrice)
{
	return fullPrice <= 0 ? fullPrice : fullPrice * std::max(0, 100 + mapEffect(hero, BonusType::JOINING_PRICE)) / 100;
}

bool slotBeginsTomorrow(const CGHeroInstance & hero, ArtifactPosition slot)
{
	if(!hero.usesNewHorizonsMovement())
		return false;
	const auto items = itemsIn(hero, slot);
	if(items.empty())
		return false;
	for(const auto type : {BonusType::SIGHT_RADIUS, BonusType::NEUTRAL_JOINING_THRESHOLD, BonusType::PASSES_NEUTRAL_ARMY,
		BonusType::JOINING_PRICE, BonusType::BUILDING_COST, BonusType::RECRUITMENT_COST,
		BonusType::TOWN_VISIT_GOLD, BonusType::VISIT_MOVEMENT, BonusType::WEEKLY_OPENING_SPELL})
	{
		const TConstBonusListPtr effects = hero.getBonusesOfType(type);
		for(const auto & bonus : *effects)
			if(bonus->source == BonusSource::ARTIFACT && items.contains(bonus->sid.as<ArtifactID>())
				&& !hero.wasWornAtDawn(bonus->sid.as<ArtifactID>()))
				return true;
	}
	const TConstBonusListPtr lent = hero.getBonusesOfType(BonusType::LENT_PERK);
	for(const auto & bonus : *lent)
		if(bonus->source == BonusSource::ARTIFACT && bonus->parameters && bonus->parameters->toNumber() == 1
			&& items.contains(bonus->sid.as<ArtifactID>()) && !hero.wasWornAtDawn(bonus->sid.as<ArtifactID>()))
			return true;
	if(!changesMovement(hero))
		return false;
	const auto day = hero.getItemDay();
	const auto movement = added(hero, sailing(hero));
	return std::ranges::any_of(items, [&](ArtifactID item) { return movement.contains(item) && !day.given.contains(item); });
}

int32_t idleMovement(const CGHeroInstance & hero)
{
	if(!hero.usesNewHorizonsMovement() || !changesMovement(hero))
		return 0;
	const bool sea = sailing(hero);
	const TConstBonusListPtr bonuses = hero.getBonusesOfType(BonusType::MOVEMENT,
		sea ? BonusCustomSubtype::heroMovementSea : BonusCustomSubtype::heroMovementLand);
	if(std::ranges::none_of(*bonuses, [](const auto & bonus) { return bonus->source == BonusSource::ARTIFACT; }))
		return 0;
	const auto day = hero.getItemDay();
	int32_t result = 0;
	for(const auto & [item, amount] : added(hero, sea))
		if(!day.given.contains(item))
			result += amount;
	return result;
}

void recordGift(CGHeroInstance & hero, int32_t before)
{
	if(!hero.usesNewHorizonsMovement())
		return;
	auto record = hero.getItemDay();
	int64_t total = 0;
	for(const auto & [item, given] : record.given)
		total += given;
	if(total > before)
		scale(record, std::max(0, before), total);
	hero.recordItemDay(std::move(record));
}

WornMovement wornMovement(const CGHeroInstance & hero, bool sea)
{
	WornMovement result;
	result.amounts = added(hero, sea);
	for(const auto & [slot, info] : hero.artifactsWorn)
	{
		const auto * item = info.locked ? nullptr : info.getArt();
		if(!item)
			continue;
		result.places[item->getTypeId()].insert(slot);
		for(const auto & part : item->getPartsInfo())
			result.places[part.getArtifact()->getTypeId()].insert(part.slot == ArtifactPosition::PRE_FIRST ? slot : part.slot);
	}
	return result;
}

int32_t settle(ItemDay & day, const WornMovement & before, const WornMovement & after)
{
	// What each item adds now and did not add before the change.
	auto gained = after.amounts;
	for(auto & [item, amount] : gained)
		if(const auto old = before.amounts.find(item); old != before.amounts.end())
			amount = std::max(0, amount - old->second);

	const auto takesPlaceOf = [&](ArtifactID item, ArtifactID old)
	{
		const auto now = after.places.find(item);
		const auto then = before.places.find(old);
		return now != after.places.end() && then != before.places.end()
			&& std::ranges::any_of(now->second, [&](ArtifactPosition slot) { return then->second.contains(slot); });
	};

	int32_t lost = 0;
	std::map<ArtifactID, int32_t> covered;
	for(auto & [old, given] : day.given)
	{
		if(after.amounts.contains(old))
			continue;
		for(auto & [item, amount] : gained)
		{
			if(!takesPlaceOf(item, old))
				continue;
			const int32_t part = std::min(amount, given);
			amount -= part;
			given -= part;
			covered[item] += part;
		}
		lost += given;
		given = 0;
	}
	for(const auto & [item, amount] : covered)
		day.given[item] += amount;
	std::erase_if(day.given, [](const auto & entry) { return entry.second <= 0; });
	return lost;
}

int32_t movementCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot)
{
	const auto day = hero.getItemDay();
	int64_t cost = 0;
	for(const auto & item : itemsIn(hero, slot))
		if(const auto given = day.given.find(item); given != day.given.end())
			cost += given->second;
	return static_cast<int32_t>(std::min<int64_t>(cost, hero.movementPointsRemaining()));
}

int32_t manaCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot)
{
	if(!newHorizonsMagic::spellPointRulesActive(hero.getMagicRules()))
		return 0;
	const auto items = itemsIn(hero, slot);
	if(items.empty())
		return 0;
	const TConstBonusListPtr bonuses = hero.getBonusesOfType(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::KNOWLEDGE));
	// A bonus can be a share of the hero's own Knowledge, so compare the totals and not the bonus values.
	BonusList kept = *bonuses;
	kept.remove_if([&items](const Bonus * bonus)
	{
		return bonus->source == BonusSource::ARTIFACT && items.contains(bonus->sid.as<ArtifactID>());
	});
	const int32_t knowledge = bonuses->totalValue() - kept.totalValue();
	const int32_t left = hero.manaLimitForKnowledge(hero.getPrimSkillLevel(PrimarySkill::KNOWLEDGE) - knowledge, 0);
	return std::max(0, hero.getNormalSpellPoints() - left);
}
}
