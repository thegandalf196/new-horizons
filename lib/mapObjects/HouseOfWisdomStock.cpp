/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HouseOfWisdomStock.h"
#include "CGTownInstance.h"
#include "CGMarket.h"
#include "../GameLibrary.h"
#include "../callback/Calendar.h"
#include "../callback/IGameEventCallback.h"
#include "../callback/IGameInfoCallback.h"
#include "../callback/IGameRandomizer.h"
#include "../entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../networkPacks/PacksForClient.h"
#include "../spells/CSpell.h"
#include "../spells/CSpellHandler.h"
#include "../spells/NewHorizonsMagic.h"
#include "../spells/NewHorizonsSpellAvailability.h"

namespace newHorizonsHouseOfWisdom
{
bool candidate(const JsonNode & magicRules, SpellID spellId, const IGameInfoCallback & callback)
{
	if(!newHorizonsMagic::rulesActive(magicRules)
		|| !newHorizonsMagic::spellAllowedBySavedRoster(magicRules, spellId)
		|| !newHorizonsMagic::spellAvailableForOrdinaryAcquisition(magicRules, spellId)
		|| !callback.isAllowed(spellId))
		return false;

	const auto * spell = spellId.toSpell();
	return spell && spell->isCommonHeroSpell() && !spell->isAdventure() && spell->getLevel() > 0;
}

std::vector<SpellID> candidates(const JsonNode & magicRules, const IGameInfoCallback & callback)
{
	std::vector<SpellID> result;
	if(!newHorizonsMagic::rulesActive(magicRules))
		return result;

	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell || !candidate(magicRules, spell->getId(), callback))
			continue;
		result.push_back(spell->getId());
	}
	return result;
}

std::vector<SpellID> drawStock(const JsonNode & magicRules, const IGameInfoCallback & callback, vstd::RNG & rng)
{
	std::vector<SpellID> result;
	std::vector<SpellID> remaining = candidates(magicRules, callback);
	while(!remaining.empty() && result.size() < INITIAL_STOCK_SIZE)
	{
		const auto selected = rng.nextInt(0, static_cast<int>(remaining.size()) - 1);
		result.push_back(remaining[selected]);
		remaining.erase(remaining.begin() + selected);
	}
	return result;
}

bool refreshDue(int32_t lastRefreshMonth, const Calendar & calendar)
{
	return calendar.getCurrentDay() > 0 && calendar.getDayOfMonth() == 1 && calendar.getMonth() > lastRefreshMonth;
}

TResource discountedGold(TResource baseGold, int discountPercent)
{
	if(baseGold < 0)
		throw std::runtime_error("Negative House of Wisdom scroll price");
	const int64_t percent = std::clamp(discountPercent, 0, MAXIMUM_DISCOUNT_PERCENT);
	return static_cast<TResource>(int64_t{baseGold} - int64_t{baseGold} * percent / 100);
}

newHorizonsEstates::ArtifactPurchaseQuote scrollQuote(const SpellID & spell, const CGHeroInstance * buyer, bool hoarderReserved)
{
	const auto base = price(spell);
	auto result = newHorizonsEstates::artifactPurchaseQuote(base, buyer, hoarderReserved);
	const int tomes = newHorizonsHeroes::ancientTomesDiscountPercent(buyer);
	const auto connoisseurGold = discountedGold(base[EGameResID::GOLD], tomes);
	if(tomes > 0 && connoisseurGold <= result.cost[EGameResID::GOLD])
	{
		result.cost[EGameResID::GOLD] = connoisseurGold;
		result.usesHoarder = false;
	}
	result.cost[EGameResID::GOLD] = std::max(result.cost[EGameResID::GOLD],
		discountedGold(base[EGameResID::GOLD], MAXIMUM_DISCOUNT_PERCENT));
	return result;
}
}

void CGTownInstance::initializeHouseOfWisdomScrolls(IGameRandomizer & gameRandomizer)
{
	if(newHorizonsHouseOfWisdomInitialized
		|| !newHorizonsHouseOfWisdom::eligible(this, cb->getMagicRules()))
		return;

	newHorizonsHouseOfWisdomScrolls = newHorizonsHouseOfWisdom::drawStock(cb->getMagicRules(), *cb, gameRandomizer.getDefault());
	newHorizonsHouseOfWisdomInitialized = true;
	newHorizonsHouseOfWisdomRefreshMonth = std::max(1, cb->getCalendar().getMonth());
}

void CGTownInstance::refreshHouseOfWisdomScrolls(IGameEventCallback & gameEvents, IGameRandomizer & gameRandomizer) const
{
	const auto calendar = cb->getCalendar();
	if(!newHorizonsHouseOfWisdom::eligible(this, cb->getMagicRules())
		|| !newHorizonsHouseOfWisdom::refreshDue(newHorizonsHouseOfWisdomRefreshMonth, calendar))
		return;

	// Every unsold offer is replaced; each town draws its own stock in object order.
	SetHouseOfWisdomScrolls stock;
	stock.townId = id;
	stock.scrolls = newHorizonsHouseOfWisdom::drawStock(cb->getMagicRules(), *cb, gameRandomizer.getDefault());
	stock.refreshMonth = calendar.getMonth();
	gameEvents.sendAndApply(stock);
}

const std::vector<SpellID> & CGTownInstance::getHouseOfWisdomScrolls() const
{
	return newHorizonsHouseOfWisdomScrolls;
}

void CGTownInstance::setHouseOfWisdomScrolls(std::vector<SpellID> scrolls, std::optional<int32_t> refreshMonth)
{
	newHorizonsHouseOfWisdomScrolls = std::move(scrolls);
	newHorizonsHouseOfWisdomInitialized = true;
	if(refreshMonth)
		newHorizonsHouseOfWisdomRefreshMonth = *refreshMonth;
}
