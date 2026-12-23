/*
 * NewHorizonsEagleEye.cpp, part of VCMI engine
 * License: GNU General Public License v2 or later; see license.txt
 */
#include "StdInc.h"
#include "NewHorizonsEagleEye.h"
#include "NewHorizonsMagic.h"
#include "../entities/hero/NewHorizonsLearningSpecialties.h"
#include "NewHorizonsSpellAvailability.h"
#include "../GameLibrary.h"
#include "../bonuses/BonusList.h"
#include "../mapObjects/CGHeroInstance.h"
#include <vcmi/spells/Spell.h>

namespace newHorizonsEagleEye
{
namespace
{
bool rulesApply(const CGHeroInstance * hero)
{
	return hero && newHorizonsMagic::rulesActive(hero->getMagicRules())
		&& hero->getMagicRules()["rulesetVersion"].Integer() == newHorizonsMagic::CURRENT_RULESET_VERSION;
}
}

bool enabled(const CGHeroInstance * hero)
{
	return rulesApply(hero) && hero->hasActivePerk(std::string(SKILL_ID), std::string(PERK_ID));
}

int32_t itemLevelLimit(const CGHeroInstance * hero)
{
	if(!rulesApply(hero))
		return 0;
	int32_t result = 0;
	const TConstBonusListPtr bonuses = hero->getBonusesOfType(BonusType::LEARN_BATTLE_SPELL_LEVEL_LIMIT);
	for(const auto & bonus : *bonuses)
		if(bonus->source == BonusSource::ARTIFACT)
			result = std::max(result, bonus->val);
	return result;
}

bool learns(const CGHeroInstance * hero)
{
	return enabled(hero) || itemLevelLimit(hero) > 0;
}

std::vector<SpellID> selectSpells(const CGHeroInstance * hero,
	const std::vector<SpellID> & enemyHeroCasts)
{
	const bool perk = enabled(hero);
	const int32_t highestLevel = perk ? GameConstants::SPELL_LEVELS : itemLevelLimit(hero);
	if(highestLevel <= 0)
		return {};
	std::vector<SpellID> eligible;
	for(const auto spellId : enemyHeroCasts)
	{
		if(vstd::contains(eligible, spellId)
			|| !newHorizonsMagic::spellAllowedByHeroRoster(hero->getMagicRules(), spellId))
			continue;
		const auto * spell = spellId.toEntity(LIBRARY->spells());
		if(!spell)
			continue;
		const int level = hero->getSpellLevel(spell);
		if(level >= 1 && level <= highestLevel && hero->canLearnSpell(spell))
			eligible.push_back(spellId);
	}
	std::stable_sort(eligible.begin(), eligible.end(), [hero](SpellID lhs, SpellID rhs)
	{
		return hero->getSpellLevel(lhs.toEntity(LIBRARY->spells()))
			> hero->getSpellLevel(rhs.toEntity(LIBRARY->spells()));
	});
	if(!perk && eligible.size() > 1)
		eligible.resize(1, SpellID(SpellID::NONE));
	return eligible;
}
std::optional<SpellID> selectSpell(const CGHeroInstance * hero,
	const std::vector<SpellID> & enemyHeroCasts)
{
	const auto selected = selectSpells(hero, enemyHeroCasts);
	return selected.empty() ? std::nullopt : std::optional(selected.front());
}
}
