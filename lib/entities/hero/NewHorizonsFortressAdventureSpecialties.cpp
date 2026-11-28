/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsFortressAdventureSpecialties.h"
#include "NewHorizonsFortressSpecialties.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../CCreatureHandler.h"
#include <limits>
namespace newHorizonsHeroes
{
int windWitchSpeed(const CGHeroInstance * hero)
{
	const auto * rules = fortressRules(hero, "core:voy");
	if(!rules || !rules->windWitch) return 0;
	const auto & row = *rules->windWitch;
	return static_cast<int>(hero->level) >= row.increasedFromLevel ? row.increasedSpeed : row.speed;
}
int windWitchSeaMovementPercent(const CGHeroInstance * hero)
{
	const auto * rules = fortressRules(hero, "core:voy");
	return rules && rules->windWitch ? rules->windWitch->seaMovementPercent : 0;
}
int mendingRestoredCreatures(const CGHeroInstance * hero, CreatureID creature, int initialCount, int survivingCount)
{
	const auto * rules = fortressRules(hero, "core:verdish");
	if(!rules || !rules->mending || initialCount <= survivingCount || survivingCount < 0 || !creature.hasValue()) return 0;
	const auto * type = creature.toCreature();
	if(!type || type->hasBonusOfType(BonusType::UNDEAD) || type->hasBonusOfType(BonusType::NON_LIVING)
		|| type->hasBonusOfType(BonusType::MECHANICAL) || type->hasBonusOfType(BonusType::SIEGE_WEAPON)) return 0;
	return static_cast<int>(static_cast<int64_t>(initialCount - survivingCount)
		* rules->mending->at(static_cast<int>(hero->level)) / 1000);
}
int diligentStudentKnowledge(const CGHeroInstance * hero, int gainedLevel)
{
	const auto * rules = fortressRules(hero, "core:tiva");
	if(!rules || !rules->diligentStudent || gainedLevel <= 1) return 0;
	const auto & row = *rules->diligentStudent;
	return gainedLevel >= row.increasedFromLevel ? row.increasedKnowledgePerLevel : row.knowledgePerLevel;
}
std::array<int, GameConstants::PRIMARY_SKILLS> completeDiligentStudentGrowth(
	const CGHeroInstance & hero, std::array<int, GameConstants::PRIMARY_SKILLS> gains)
{
	const int extra = diligentStudentKnowledge(&hero, static_cast<int>(hero.level) + 1);
	auto & knowledge = gains.at(PrimarySkill::KNOWLEDGE);
	if(knowledge > std::numeric_limits<int>::max() - extra)
		throw std::overflow_error("Diligent Student Knowledge growth overflow");
	knowledge += extra;
	return gains;
}
}
