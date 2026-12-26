/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemGrimoire.h"

#include "CSpell.h"
#include "CSpellHandler.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsSpellAvailability.h"
#include "../GameLibrary.h"
#include "../StartInfo.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"
#include "../callback/IGameInfoCallback.h"
#include "../mapObjects/CGHeroInstance.h"

namespace itemGrimoire
{
namespace
{
/// Mixes the game and the spell into a number that decides the spell's place in the order.
uint64_t placeInOrder(uint64_t game, int32_t spell)
{
	uint64_t result = game + 0x9e3779b97f4a7c15ULL * (static_cast<uint64_t>(spell) + 1);
	result = (result ^ (result >> 30)) * 0xbf58476d1ce4e5b9ULL;
	result = (result ^ (result >> 27)) * 0x94d049bb133111ebULL;
	return result ^ (result >> 31);
}

bool belongs(const CGHeroInstance & hero, const CSpell & spell, int32_t highestLevel)
{
	const auto & rules = hero.getMagicRules();
	if(!spell.isCommonHeroSpell() || !spell.isCombat() || spell.isSpecial() || spell.isCreatureAbility()
		|| !newHorizonsMagic::spellAllowedByHeroRoster(rules, spell.getId()) || !hero.cb->isAllowed(spell.getId())
		|| rules["spells"][spell.getJsonKey()].Struct().contains("variant"))
		return false;
	const int32_t level = hero.getSpellLevel(&spell);
	return level >= 1 && level <= highestLevel;
}
}

SpellID openSpell(const CGHeroInstance & hero, int32_t weeksAhead)
{
	const int32_t highestLevel = hero.valOfBonuses(BonusType::OPEN_PAGE_SPELL);
	if(highestLevel <= 0 || !hero.cb)
		return SpellID::NONE;
	const auto * start = hero.cb->getStartInfo();
	const auto game = static_cast<uint64_t>(start ? start->startTime : 0);
	std::vector<std::pair<uint64_t, SpellID>> pages;
	for(const auto & spell : LIBRARY->spellh->objects)
		if(spell && belongs(hero, *spell, highestLevel))
			pages.emplace_back(placeInOrder(game, spell->getId().getNum()), spell->getId());
	if(pages.empty())
		return SpellID::NONE;
	std::sort(pages.begin(), pages.end(), [](const auto & left, const auto & right)
	{
		return std::make_pair(left.first, left.second.getNum()) < std::make_pair(right.first, right.second.getNum());
	});
	const auto calendar = hero.cb->getCalendar();
	const int32_t week = std::max(0, calendar.getCurrentDay() - 1) / calendar.getDaysInWeek() + weeksAhead;
	return pages[static_cast<size_t>(week) % pages.size()].second;
}

std::optional<BonusSourceID> sourceOf(const CGHeroInstance & hero, const SpellID & spell)
{
	if(!spell.hasValue())
		return std::nullopt;
	if(const auto borrowed = hero.getFirstBonus(Selector::typeSubtype(BonusType::BORROWED_SPELL, BonusSubtypeID(spell))))
		return borrowed->sid;
	if(!hero.hasBonusOfType(BonusType::OPEN_PAGE_SPELL) || openSpell(hero) != spell)
		return std::nullopt;
	const auto item = hero.getFirstBonus(Selector::type()(BonusType::OPEN_PAGE_SPELL));
	return item ? std::optional(item->sid) : std::nullopt;
}
}
