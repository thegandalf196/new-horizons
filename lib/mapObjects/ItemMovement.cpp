/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemMovement.h"

#include "CGHeroInstance.h"
#include "MiscObjects.h"
#include "../bonuses/BonusList.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../pathfinder/NewHorizonsMovementBonuses.h"
#include "../spells/NewHorizonsMagic.h"

namespace newHorizonsItemMovement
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

void scale(ItemMovement & record, int64_t part, int64_t whole)
{
	for(auto & [item, given] : record.given)
		given = static_cast<int32_t>(given * part / whole);
	std::erase_if(record.given, [](const auto & entry) { return entry.second <= 0; });
}

/// The worn item in the slot and the parts it is made of.
std::set<ArtifactID> itemsIn(const CGHeroInstance & hero, ArtifactPosition slot)
{
	std::set<ArtifactID> result;
	const auto * place = hero.getSlot(slot);
	const auto * item = place && !place->locked ? place->getArt() : nullptr;
	if(!item)
		return result;
	result.insert(item->getTypeId());
	for(const auto & part : item->getPartsInfo())
		result.insert(part.getArtifact()->getTypeId());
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

ItemMovement recordOfDay(const CGHeroInstance & hero)
{
	ItemMovement result;
	const auto * boat = hero.inBoat() ? hero.getBoat() : nullptr;
	result.sea = boat && boat->layer == EPathfindingLayer::SAIL;
	// An airship has its own daily Movement, which no item changes.
	if(!boat || result.sea)
		result.given = added(hero, result.sea);
	return result;
}

void recordRefill(CGHeroInstance & hero)
{
	if(!hero.usesNewHorizonsMovement())
		return;
	auto record = recordOfDay(hero);
	if(!record.given.empty())
	{
		const int32_t limit = hero.movementPointsLimit();
		// Movement above the limit, such as that carried over from yesterday, is not the items'.
		if(limit > 0)
			scale(record, std::min(hero.movementPointsRemaining(), limit), limit);
	}
	hero.recordItemMovement(std::move(record));
}

void recordGift(CGHeroInstance & hero, int32_t before)
{
	if(!hero.usesNewHorizonsMovement())
		return;
	auto record = hero.getItemMovement();
	int64_t total = 0;
	for(const auto & [item, given] : record.given)
		total += given;
	if(total > before)
		scale(record, std::max(0, before), total);
	hero.recordItemMovement(std::move(record));
}

int32_t settle(ItemMovement & day, const std::map<ArtifactID, int32_t> & before, const std::map<ArtifactID, int32_t> & after)
{
	const auto amount = [](const std::map<ArtifactID, int32_t> & items, ArtifactID item)
	{
		const auto found = items.find(item);
		return found == items.end() ? 0 : found->second;
	};
	int32_t lost = 0;
	for(auto & [item, given] : day.given)
	{
		if(after.contains(item))
			continue;
		lost += given;
		given = 0;
	}
	for(const auto & [item, now] : after)
	{
		const int32_t covered = std::clamp(now - amount(before, item), 0, lost);
		if(covered == 0)
			continue;
		day.given[item] += covered;
		lost -= covered;
	}
	std::erase_if(day.given, [](const auto & entry) { return entry.second <= 0; });
	return lost;
}

int32_t movementCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot)
{
	const auto day = hero.getItemMovement();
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
	int32_t knowledge = 0;
	const TConstBonusListPtr bonuses = hero.getBonusesOfType(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::KNOWLEDGE));
	for(const auto & bonus : *bonuses)
		if(bonus->source == BonusSource::ARTIFACT && items.contains(bonus->sid.as<ArtifactID>()))
			knowledge += bonus->val;
	const int32_t left = hero.manaLimitForKnowledge(hero.getPrimSkillLevel(PrimarySkill::KNOWLEDGE) - knowledge, 0);
	return std::max(0, hero.getNormalSpellPoints() - left);
}
}
