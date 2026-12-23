/*
 * TavernHeroesPool.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../entities/hero/NewHorizonsHoardedPower.h"
#include "TavernHeroesPool.h"
#include "../spells/NewHorizonsMagic.h"
#include "../pathfinder/NewHorizonsMarchLeft.h"

#include "CGameState.h"

#include "../callback/Calendar.h"

#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/army/CSimpleArmy.h"
#include "../entities/hero/NewHorizonsCommandArmy.h"
#include "../mapping/CMap.h"

TavernHeroesPool::TavernHeroesPool(CGameState * owner)
	: owner(owner)
{}

void TavernHeroesPool::setGameState(CGameState * newOwner)
{
	owner = newOwner;
}

std::map<HeroTypeID, CGHeroInstance*> TavernHeroesPool::unusedHeroesFromPool() const
{
	std::map<HeroTypeID, CGHeroInstance*> pool;

	for (const auto & hero : heroesPool)
		pool[hero] = owner->getMap().tryGetFromHeroPool(hero);

	for(const auto & slot : currentTavern)
		pool.erase(slot.hero);

	return pool;
}

TavernSlotRole TavernHeroesPool::getSlotRole(HeroTypeID hero) const
{
	for (auto const & slot : currentTavern)
	{
		if (slot.hero == hero)
			return slot.role;
	}
	return TavernSlotRole::NONE;
}

void TavernHeroesPool::setHeroForPlayer(PlayerColor player, TavernHeroSlot slot, HeroTypeID hero, CSimpleArmy & army, TavernSlotRole role, bool replenishPoints)
{
	if (hero == HeroTypeID::NONE)
	{
		vstd::erase_if(currentTavern, [&](const TavernSlot & entry){ return entry.player == player && entry.slot == slot; });
		return;
	}

	auto h = owner->getMap().tryGetFromHeroPool(hero);
	assert(h != nullptr);
	// A hero who marched today (or took marched troops) and was dismissed must not
	// come back from the tavern the same day with his spent movement restored.
	const auto day = owner->getCalendar().getCurrentDay();
	const int retainedMarch = newHorizonsMarchLeft::armyMarchLeft(*h, day);
	const bool replacesArmy = static_cast<bool>(army);

	if(army && h->getArmyCommand())
	{
		std::vector<newHorizonsHeroes::CommandPlacementStack> stacks;
		for(const auto & [position, row] : army.army)
			stacks.push_back({row.first, row.second, newHorizonsHeroes::commandArmyCreatureTraits(*h, row.first), position});
		const auto plan = newHorizonsHeroes::planCommandPlacement(h->getArmyCommand()->effective(), stacks);
		if(!plan) throw std::runtime_error("Tavern hero army cannot fit its unlocked Command slots");
		CSimpleArmy arranged;
		for(const auto & row : *plan)
			arranged.setCreature(row.slot, stacks[row.inputIndex].creature, static_cast<TQuantity>(stacks[row.inputIndex].count));
		h->setToArmy(arranged);
	}
	else if(army)
		h->setToArmy(army);
	vstd::erase_if(currentTavern, [&](const TavernSlot & entry){ return entry.player == player && entry.slot == slot; });

	if (replenishPoints)
	{
		if(retainedMarch == newHorizonsMarchLeft::FULL)
		{
			h->setMovementPoints(h->movementPointsLimit());
			newHorizonsItemMovement::recordRefill(*h);
		}
		else if(replacesArmy)
			// A second offer may replace this one today. Changing the offered army must not erase the first receipt.
			for(const auto & [slot, stack] : h->Slots())
				stack->lowerMarchLeft(day, retainedMarch);
		h->setNormalSpellPoints(h->manaLimit());
	}

	TavernSlot newSlot;
	newSlot.hero = hero;
	newSlot.player = player;
	newSlot.role = role;
	newSlot.slot = slot;

	currentTavern.push_back(newSlot);

	std::ranges::sort(currentTavern, [](const TavernSlot & left, const TavernSlot & right)
	{
		if (left.slot == right.slot)
			return left.player < right.player;
		else
			return left.slot < right.slot;
	});
}

bool TavernHeroesPool::isHeroAvailableFor(HeroTypeID hero, PlayerColor color) const
{
	if (perPlayerAvailability.count(hero))
		return perPlayerAvailability.at(hero).count(color) != 0;

	return true;
}

std::vector<const CGHeroInstance *> TavernHeroesPool::getHeroesFor(PlayerColor color) const
{
	std::vector<const CGHeroInstance *> result;

	for(const auto & slot : currentTavern)
	{
		assert(slot.hero.hasValue());
		if (slot.player == color)
			result.push_back(owner->getMap().tryGetFromHeroPool(slot.hero));
	}

	return result;
}

std::shared_ptr<CGHeroInstance> TavernHeroesPool::takeHeroFromPool(HeroTypeID hero)
{
	assert(vstd::contains(heroesPool, hero));
	vstd::erase(heroesPool, hero);
	vstd::erase_if(currentTavern, [&](const TavernSlot & entry){
		return entry.hero == hero;
	});

	return owner->getMap().tryTakeFromHeroPool(hero);
}

void TavernHeroesPool::onNewDay(bool completedDay)
{
	auto unusedHeroes = unusedHeroesFromPool();
	const bool newWeek = owner->getCalendar().getDayOfWeek() == 1;

	for(auto & heroID : heroesPool)
	{
		auto heroPtr = owner->getMap().tryGetFromHeroPool(heroID);
		assert(heroPtr);
		// Pooled heroes are not part of CMap::objects and therefore do not see
		// GameStatePackVisitor's on-map daily reset. The flag is inert for legacy
		// rules, so clearing it unconditionally is safe and prevents a dismissed
		// New Horizons hero from carrying yesterday's cast into a later hire.
		heroPtr->resetNewHorizonsAdventureSpellCastToday();
		// A pooled hero receives no owned weekly income snapshot. Do not retain
		// last week's Investor amount for a later midweek rehire.
		if(newWeek)
			heroPtr->setNewHorizonsInvestorDailyGold(0);

		heroPtr->removeBonusesRecursive(Bonus::OneDay);
		heroPtr->reduceBonusDurations(Bonus::NDays);
		heroPtr->reduceBonusDurations(Bonus::OneWeek);

		if(newHorizonsMagic::spellPointRulesActive(heroPtr->getMagicRules())
			&& newHorizonsHeroes::hoardedPowerCap(*heroPtr))
		{
			heroPtr->clampSpellPointsToCapacity();
			newHorizonsHeroes::reconcileHoardedPowerBuffer(*heroPtr, nullptr);
		}

		// do not access heroes who are not present in tavern of any players
		if (vstd::contains(unusedHeroes, heroID))
			continue;

		// Ordinary regeneration observes the expired daily bonuses.
		const auto recovery = newHorizonsHeroes::dailySpellPointRecovery(*heroPtr, completedDay);
		heroPtr->setNormalSpellPoints(recovery.normal);
		if(recovery.bufferGain > 0)
			heroPtr->grantBufferSpellPoints(recovery.bufferGain);
		heroPtr->setMovementPoints(heroPtr->movementPointsLimit());
		newHorizonsItemMovement::recordRefill(*heroPtr);
	}
}

void TavernHeroesPool::addHeroToPool(HeroTypeID hero)
{
	assert(!vstd::contains(heroesPool, hero));
	heroesPool.push_back(hero);
}

void TavernHeroesPool::setAvailability(HeroTypeID hero, std::set<PlayerColor> mask)
{
	perPlayerAvailability[hero] = mask;
}
