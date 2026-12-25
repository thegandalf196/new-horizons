/*
 * BasicTypes.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"

#include "GameLibrary.h"
#include "GameConstants.h"
#include "IGameSettings.h"
#include "bonuses/BonusList.h"
#include "battle/NewHorizonsNecromancyCombat.h"
#include "bonuses/Bonus.h"
#include "bonuses/IBonusBearer.h"
#include "entities/creature/CreatureAttackSkill.h"

#include <vcmi/Creature.h>
#include <vcmi/Faction.h>
#include <vcmi/FactionMember.h>
#include <vcmi/FactionService.h>

bool AFactionMember::isNativeTerrain(TerrainId terrain) const
{
	//this code is used in the TerrainLimiter::limit to setup battle bonuses
	//and in the CGHeroInstance::getNativeTerrain() to setup movement bonuses or/and penalties.
	return getBonusBearer()->hasBonusOfType(BonusType::TERRAIN_NATIVE) || getFactionID().toEntity(LIBRARY)->isNativeTerrain(terrain);
}

int32_t AFactionMember::magicResistance() const
{
	si32 val = getBonusBearer()->valOfBonuses(BonusType::MAGIC_RESISTANCE);
	vstd::amin (val, 100);
	return val;
}

int AFactionMember::getAttack(bool ranged) const
{
	return creatureAttackSkill::value(*getBonusBearer(), ranged);
}

int AFactionMember::getDefense(bool ranged) const
{
	return getBonusBearer()->valOfBonuses(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::DEFENSE));
}

int AFactionMember::getMinDamage(bool ranged) const
{
	const std::string cachingStr = "type_CREATURE_DAMAGEs_0Otype_CREATURE_DAMAGEs_1";
	static const auto selector = Selector::typeSubtype(BonusType::CREATURE_DAMAGE, BonusCustomSubtype::creatureDamageBoth).Or(Selector::typeSubtype(BonusType::CREATURE_DAMAGE, BonusCustomSubtype::creatureDamageMin));
	return getBonusBearer()->valOfBonuses(selector, cachingStr);
}

int AFactionMember::getMaxDamage(bool ranged) const
{
	const std::string cachingStr = "type_CREATURE_DAMAGEs_0Otype_CREATURE_DAMAGEs_2";
	static const auto selector = Selector::typeSubtype(BonusType::CREATURE_DAMAGE, BonusCustomSubtype::creatureDamageBoth).Or(Selector::typeSubtype(BonusType::CREATURE_DAMAGE, BonusCustomSubtype::creatureDamageMax));
	return getBonusBearer()->valOfBonuses(selector, cachingStr);
}

bool AFactionMember::unaffectedByMorale() const
{
	static const auto unaffectedByMoraleSelector = Selector::type()(BonusType::NON_LIVING).Or(Selector::type()(BonusType::MECHANICAL)).Or(Selector::type()(BonusType::UNDEAD))
													   .Or(Selector::type()(BonusType::SIEGE_WEAPON)).Or(Selector::type()(BonusType::NO_MORALE));

	static const std::string cachingStrUn = "AFactionMember::unaffectedByMoraleSelector";
	return getBonusBearer()->hasBonus(unaffectedByMoraleSelector, cachingStrUn);
}

std::pair<int32_t, int32_t> AFactionMember::getMoraleLimits() const
{
	const int32_t maxGoodMorale = static_cast<int32_t>(LIBRARY->engineSettings()->getVector(EGameSettings::COMBAT_GOOD_MORALE_CHANCE).size());
	const int32_t maxBadMorale = -static_cast<int32_t>(LIBRARY->engineSettings()->getVector(EGameSettings::COMBAT_BAD_MORALE_CHANCE).size());
	return {maxBadMorale, maxGoodMorale};
}

/// Morale that the enemy's spells and items would take but an item keeps. An effect of an enemy
/// item names its owner; a creature's own losses do not.
static int64_t moraleKeptFromEnemies(const IBonusBearer & bearer, const BonusList & morale)
{
	if(!bearer.hasBonusOfType(BonusType::ENEMY_MORALE_REDUCTION))
		return 0;
	int64_t lost = 0;
	for(const auto & bonus : morale)
		if(bonus->val < 0 && (bonus->source == BonusSource::SPELL_EFFECT || bonus->bonusOwner != PlayerColor::CANNOT_DETERMINE))
			lost -= bonus->val;
	return (lost * std::clamp(bearer.valOfBonuses(BonusType::ENEMY_MORALE_REDUCTION), 0, 100) + 99) / 100;
}

int AFactionMember::moraleValAndBonusList(TConstBonusListPtr & bonusList) const
{
	return moraleValAndBonusList(bonusList, 0);
}

TConstBonusListPtr AFactionMember::getMoraleBonuses() const
{
	return getBonusBearer()->getBonusesOfType(BonusType::MORALE);
}

int AFactionMember::moraleValAndBonusList(TConstBonusListPtr & bonusList, int32_t additionalMorale) const
{
	const auto [minMorale, maxMorale] = getMoraleLimits();

	if(getBonusBearer()->hasBonusOfType(BonusType::MAX_MORALE))
	{
		if(bonusList && !bonusList->empty())
			bonusList = std::make_shared<const BonusList>();
		return maxMorale;
	}

	if(unaffectedByMorale())
	{
		if(bonusList && !bonusList->empty())
			bonusList = std::make_shared<const BonusList>();
		return 0;
	}

	bonusList = getMoraleBonuses();

	const int64_t rawMorale = static_cast<int64_t>(bonusList->totalValue()) + additionalMorale
		+ moraleKeptFromEnemies(*getBonusBearer(), *bonusList);
	int result = static_cast<int>(std::clamp<int64_t>(rawMorale, minMorale, maxMorale));
	if(getBonusBearer()->hasBonusOfType(BonusType::MINIMUM_MORALE))
		result = std::max(result, getBonusBearer()->valOfBonuses(BonusType::MINIMUM_MORALE));
	return std::clamp(result, minMorale, maxMorale);
}

std::pair<int32_t, int32_t> AFactionMember::getLuckLimits() const
{
	int32_t maxGoodLuck = LIBRARY->engineSettings()->getVector(EGameSettings::COMBAT_GOOD_LUCK_CHANCE).size();
	int32_t maxBadLuck = - (int32_t) LIBRARY->engineSettings()->getVector(EGameSettings::COMBAT_BAD_LUCK_CHANCE).size();
	return {maxBadLuck, maxGoodLuck};
}

int AFactionMember::luckValAndBonusList(TConstBonusListPtr & bonusList) const
{
	const auto [maxBadLuck, maxGoodLuck] = getLuckLimits();

	if(getBonusBearer()->hasBonusOfType(BonusType::MAX_LUCK))
	{
		if(bonusList && !bonusList->empty())
			bonusList = std::make_shared<const BonusList>();
		return maxGoodLuck;
	}

	if(getBonusBearer()->hasBonusOfType(BonusType::NO_LUCK))
	{
		if(bonusList && !bonusList->empty())
			bonusList = std::make_shared<const BonusList>();
		return 0;
	}

	const auto ordinary = getBonusBearer()->getBonusesOfType(BonusType::LUCK);
	const int ordinaryLuck = ordinary->totalValue();
	int additionalLuck = 0;
	bonusList = newHorizonsNecromancy::appendLuckBonuses(*this, ordinary, additionalLuck);
	return static_cast<int>(std::clamp<int64_t>(static_cast<int64_t>(ordinaryLuck) + additionalLuck,
		maxBadLuck, maxGoodLuck));
}

int AFactionMember::moraleVal() const
{
	TConstBonusListPtr tmp = nullptr;
	return moraleValAndBonusList(tmp);
}

int AFactionMember::moraleValWithBonus(int32_t additionalMorale) const
{
	TConstBonusListPtr tmp = nullptr;
	return moraleValAndBonusList(tmp, additionalMorale);
}

int AFactionMember::luckVal() const
{
	TConstBonusListPtr tmp = nullptr;
	return luckValAndBonusList(tmp);
}

ui32 ACreature::getMaxHealth() const
{
	auto value = getBonusBearer()->valOfBonuses(BonusType::STACK_HEALTH);
	return std::max(1, value); //never 0
}

ui32 ACreature::getMovementRange() const
{
	//war machines cannot move
	if (getBonusBearer()->hasBonusOfType(BonusType::SIEGE_WEAPON))
		return 0;

	if (getBonusBearer()->hasBonusOfType(BonusType::BIND_EFFECT))
		return 0;

	return std::max(0, getBonusBearer()->valOfBonuses(BonusType::STACKS_SPEED)
		+ getBonusBearer()->valOfBonuses(BonusType::STACKS_MOVEMENT_RANGE));
}

int32_t ACreature::getInitiative(int turn) const
{
	if (turn == 0)
	{
		static const auto initiativeSelector = Selector::type()(BonusType::STACKS_INITIATIVE_BASE);
		if(getBonusBearer()->hasBonus(initiativeSelector))
			return getBonusBearer()->valOfBonuses(initiativeSelector);

		return getBonusBearer()->valOfBonuses(BonusType::STACKS_SPEED);
	}
	else
	{
		const std::string cachingStrSI = "type_STACKS_INITIATIVE_BASE_turns_" + std::to_string(turn);
		const auto initiativeSelector = Selector::type()(BonusType::STACKS_INITIATIVE_BASE).And(Selector::turns(turn));
		if(getBonusBearer()->hasBonus(initiativeSelector, cachingStrSI + "_presence"))
			return getBonusBearer()->valOfBonuses(initiativeSelector, cachingStrSI);

		const std::string cachingStrSS = "type_STACKS_SPEED_turns_" + std::to_string(turn);
		return getBonusBearer()->valOfBonuses(Selector::type()(BonusType::STACKS_SPEED).And(Selector::turns(turn)), cachingStrSS);
	}
}

ui32 ACreature::getMovementRange(int turn) const
{
	if (turn == 0)
		return getMovementRange();

	const std::string cachingStrSW = "type_SIEGE_WEAPON_turns_" + std::to_string(turn);
	const std::string cachingStrBE = "type_BIND_EFFECT_turns_" + std::to_string(turn);
	const std::string cachingStrSS = "type_STACKS_SPEED_turns_" + std::to_string(turn);
	const std::string cachingStrSMR = "type_STACKS_MOVEMENT_RANGE_turns_" + std::to_string(turn);

	//war machines cannot move
	if(getBonusBearer()->hasBonus(Selector::type()(BonusType::SIEGE_WEAPON).And(Selector::turns(turn)), cachingStrSW))
		return 0;

	if(getBonusBearer()->hasBonus(Selector::type()(BonusType::BIND_EFFECT).And(Selector::turns(turn)), cachingStrBE))
		return 0;

	return std::max(0,
		getBonusBearer()->valOfBonuses(Selector::type()(BonusType::STACKS_SPEED).And(Selector::turns(turn)), cachingStrSS)
		+ getBonusBearer()->valOfBonuses(Selector::type()(BonusType::STACKS_MOVEMENT_RANGE).And(Selector::turns(turn)), cachingStrSMR));
}

bool ACreature::isLiving() const
{
	return getBonusBearer()->hasBonusOfType(BonusType::LIVING);
}
