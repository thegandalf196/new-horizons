/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsConfluxAdventureSpecialties.h"
#include "NewHorizonsConfluxSpecialties.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../spells/CSpell.h"
#include <limits>
namespace newHorizonsHeroes
{
int battleTestedAward(const CGHeroInstance & hero)
{
	const auto * rules = confluxRules(&hero, "core:brissa");
	if(!rules || !rules->battleTested)
		return 0;
	const auto & row = *rules->battleTested;
	const int64_t cap = int64_t{row.maximumSpellPowerPerLevel} * std::max(1, static_cast<int>(hero.level));
	const auto available = static_cast<int>(std::min<int64_t>({row.spellPowerPerVictory,
		std::max<int64_t>(0, cap - hero.getBattleTestedSpellPower()),
		int64_t{std::numeric_limits<int32_t>::max()} - hero.getBattleTestedSpellPower()}));
	const auto change = hero.projectPrimarySkillChange(PrimarySkill::SPELL_POWER, available, ChangeValueMode::RELATIVE);
	return change.after - change.before;
}

int64_t wiseBenefactorGold(const CGHeroInstance * hero, const CSpell & spell)
{
	const auto * rules = confluxRules(hero, "core:gelare");
	if(!rules || !rules->wiseBenefactor)
		return 0;
	const auto & row = *rules->wiseBenefactor;
	const int64_t percent = 100 + int64_t{row.goldBonusPercentPerLevel} * std::max(0, static_cast<int>(hero->level) - 1);
	return int64_t{row.goldPerSpellLevel} * std::max(0, hero->getSpellLevel(&spell)) * percent / 100;
}

int ancientTomesDiscountPercent(const CGHeroInstance * hero)
{
	const auto * rules = confluxRules(hero, "core:gelare");
	return rules && rules->ancientTomes ? rules->ancientTomes->at(static_cast<int>(hero->level)) : 0;
}

TResource wiseBenefactorReward(const CGHeroInstance * hero, const std::set<SpellID> & spells, TResource currentGold)
{
	if(!hero || !hero->getOwner().isValidPlayer())
		return 0;
	const auto * rules = confluxRules(hero, "core:gelare");
	if(!rules || !rules->wiseBenefactor)
		return 0;
	int64_t total = 0;
	const int64_t headroom = std::max<int64_t>(0, GameConstants::PLAYER_RESOURCES_CAP - std::max(0, currentGold));
	for(const auto spell : spells)
	{
		if(!spell.hasValue() || hero->spellbookContainsSpell(spell))
			continue;
		if(const auto * definition = spell.toSpell())
			total = std::min(headroom, total + wiseBenefactorGold(hero, *definition));
	}
	return static_cast<TResource>(total);
}

int goldNoseBonusPermille(const CGHeroInstance * hero)
{
	const auto * rules = confluxRules(hero, "core:grindan");
	return rules && rules->goldNose ? rules->goldNose->at(hero->level) : 0;
}

ResourceSet goldNosePickup(const ResourceSet & original, const ResourceSet & effective, const CGHeroInstance * hero)
{
	ResourceSet result = effective;
	if(original[EGameResID::GOLD] <= 0)
		return result;
	const int64_t extra = int64_t{original[EGameResID::GOLD]} * goldNoseBonusPermille(hero) / 1000;
	const int64_t headroom = std::max<int64_t>(0, GameConstants::PLAYER_RESOURCES_CAP - result[EGameResID::GOLD]);
	result[EGameResID::GOLD] += static_cast<int32_t>(std::min(extra, headroom));
	return result;
}
}
