/*
 * BonusCustomTypes.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "BonusCustomTypes.h"
#include "CBonusTypeHandler.h"
#include "GameLibrary.h"
#include "../modding/IdentifierStorage.h"
#include "../modding/ModScope.h"

const BonusCustomSubtype BonusCustomSubtype::creatureDamageBoth(0);
const BonusCustomSubtype BonusCustomSubtype::creatureDamageMin(1);
const BonusCustomSubtype BonusCustomSubtype::creatureDamageMax(2);
const BonusCustomSubtype BonusCustomSubtype::damageTypeAll(-1);
const BonusCustomSubtype BonusCustomSubtype::damageTypeMelee(0);
const BonusCustomSubtype BonusCustomSubtype::damageTypeRanged(1);
const BonusCustomSubtype BonusCustomSubtype::heroMovementLand(1);
const BonusCustomSubtype BonusCustomSubtype::heroMovementSea(0);
const BonusCustomSubtype BonusCustomSubtype::rebirthRegular(0);
const BonusCustomSubtype BonusCustomSubtype::rebirthSpecial(1);
const BonusCustomSubtype BonusCustomSubtype::visionsMonsters(0);
const BonusCustomSubtype BonusCustomSubtype::visionsHeroes(1);
const BonusCustomSubtype BonusCustomSubtype::visionsTowns(2);
const BonusCustomSubtype BonusCustomSubtype::immunityBattleWide(0);
const BonusCustomSubtype BonusCustomSubtype::immunityEnemyHero(1);
const BonusCustomSubtype BonusCustomSubtype::movementFlying(-1);
const BonusCustomSubtype BonusCustomSubtype::movementTeleporting(1);
const BonusCustomSubtype BonusCustomSubtype::freeShootingNoPenalty(0);
const BonusCustomSubtype BonusCustomSubtype::freeShootingExceptAdjacent(1);
const BonusCustomSubtype BonusCustomSubtype::spellsHelpful(1);
const BonusCustomSubtype BonusCustomSubtype::spellsHarmful(2);
const BonusCustomSubtype BonusCustomSubtype::orderPressTheAttack(16);
const BonusCustomSubtype BonusCustomSubtype::orderStandReady(17);
const BonusCustomSubtype BonusCustomSubtype::momentFirstRound(0);
const BonusCustomSubtype BonusCustomSubtype::momentAttackingTown(1);
const BonusCustomSubtype BonusCustomSubtype::momentAgainstNeutral(2);
const BonusCustomSubtype BonusCustomSubtype::momentAgainstStronger(3);

const BonusCustomSource BonusCustomSource::undeadMoraleDebuff(-2);
const BonusCustomSource BonusCustomSource::newHorizonsNoQuarter(0x4E51);
const BonusCustomSource BonusCustomSource::newHorizonsGraveDust(0x4E47);
const BonusCustomSource BonusCustomSource::lentPerk(0x4E4C);
const BonusCustomSource BonusCustomSource::changedElement(0x4E4D);

BonusCustomSubtype BonusCustomSubtype::spellLevel(int level)
{
	return BonusCustomSubtype(level);
}

BonusCustomSubtype BonusCustomSubtype::creatureLevel(int level)
{
	return BonusCustomSubtype(level);
}

BonusCustomSubtype BonusCustomSubtype::alignment(EAlignment alignment)
{
	return BonusCustomSubtype(static_cast<int32_t>(alignment));
}

si32 BonusCustomSubtype::decode(const std::string & identifier)
{
	return std::stoi(identifier);
}

std::string BonusCustomSubtype::encode(const si32 index)
{
	return std::to_string(index);
}

si32 BonusCustomSource::decode(const std::string & identifier)
{
	return std::stoi(identifier);
}

std::string BonusCustomSource::encode(const si32 index)
{
	return std::to_string(index);
}

std::string BonusTypeID::encode(int32_t index)
{
	if (index == static_cast<int32_t>(BonusType::NONE))
		return "";
	return LIBRARY->bth->bonusToString(static_cast<BonusType>(index));
}

si32 BonusTypeID::decode(const std::string & identifier)
{
	if (identifier.empty())
		return RiverId::NO_RIVER.getNum();

	return resolveIdentifier("bonus", identifier);
}

/// Bonus types whose subtype is one of the builtin "bonusSubtype" identifiers
/// (movement kind, damage range, Resistance kind and so on), not an entity.
static bool bonusSubtypeIsBuiltinIdentifier(BonusType type)
{
	switch(type)
	{
		case BonusType::MOVEMENT:
		case BonusType::WATER_WALKING:
		case BonusType::FLYING_MOVEMENT:
		case BonusType::NEGATE_ALL_NATURAL_IMMUNITIES:
		case BonusType::CREATURE_DAMAGE:
		case BonusType::FLYING:
		case BonusType::FIRST_STRIKE:
		case BonusType::GENERAL_DAMAGE_REDUCTION:
		case BonusType::PERCENTAGE_DAMAGE_BOOST:
		case BonusType::WAIT_ATTACK_DAMAGE:
		case BonusType::BATTLE_MOMENT:
		case BonusType::REBIRTH:
		case BonusType::VISIONS:
		case BonusType::SPELLS_OF_LEVEL:
		case BonusType::CREATURE_GROWTH:
		case BonusType::ELEMENTAL_SPELL_DAMAGE:
		case BonusType::ELEMENT_SPELL_COST:
		case BonusType::ELEMENT_SPELL_SLOW:
		case BonusType::HATES_LEVEL:
		case BonusType::ELEMENTAL_SPELL_DAMAGE_RECEIVED:
		case BonusType::ON_COMBAT_EVENT:
		case BonusType::RESISTANCE:
		case BonusType::RESISTANCE_PENETRATION:
		case BonusType::BEAST_ABILITY:
		case BonusType::FREE_SHOOTING:
		case BonusType::ALIGNMENT_MIX: // alignment
		case BonusType::ENEMY_SPELL_COST: // spell level
		case BonusType::HERO_SPELL_DAMAGE_RECEIVED:
		case BonusType::ORDER_DAMAGE:
			return true;
		default:
			return false;
	}
}

EntityTypeEnum bonusSubtypeEntityType(BonusType type)
{
	switch(type)
	{
		case BonusType::MAGIC_SCHOOL_SKILL:
		case BonusType::SPELL_DAMAGE:
		case BonusType::SPELLS_OF_SCHOOL:
		case BonusType::SPELL_DAMAGE_REDUCTION:
		case BonusType::SPELL_DAMAGE_REDUCTION_BASIS_POINTS:
		case BonusType::SPELL_SCHOOL_IMMUNITY:
		case BonusType::NEGATIVE_EFFECTS_IMMUNITY:
		case BonusType::FIRST_SCHOOL_SPELL_FREE:
		case BonusType::SCHOOL_SPELL_POWER:
		case BonusType::SPELL_COST_PERCENTAGE:
			return EntityTypeEnum::SPELL_SCHOOL;

		case BonusType::HATES_TRAIT:
			return EntityTypeEnum::BONUS_TYPE;

		case BonusType::HATES_FACTION:
			return EntityTypeEnum::FACTION;

		case BonusType::NO_TERRAIN_PENALTY:
			return EntityTypeEnum::TERRAIN;

		case BonusType::COMBAT_EVENT_TRIGGER:
			return EntityTypeEnum::SCRIPT;

		case BonusType::PRIMARY_SKILL:
			return EntityTypeEnum::PRIMARY_SKILL;

		case BonusType::IMPROVED_NECROMANCY:
		case BonusType::HERO_GRANTS_ATTACKS:
		case BonusType::BONUS_DAMAGE_CHANCE:
		case BonusType::BONUS_DAMAGE_PERCENTAGE:
		case BonusType::SPECIAL_UPGRADE:
		case BonusType::HATE:
		case BonusType::MANUAL_CONTROL:
		case BonusType::SKELETON_TRANSFORMER_TARGET:
		case BonusType::DEITYOFFIRE:
		case BonusType::CREATURE_WEEKLY_GROWTH:
		case BonusType::CREATURE_RECRUITMENT_COST:
			return EntityTypeEnum::CREATURE;

		case BonusType::SPELL_IMMUNITY:
		case BonusType::SPELL_DURATION:
		case BonusType::SPECIAL_ADD_VALUE_ENCHANT:
		case BonusType::SPECIAL_FIXED_VALUE_ENCHANT:
		case BonusType::SPECIAL_PECULIAR_ENCHANT:
		case BonusType::SPECIAL_SPELL_LEV:
		case BonusType::SPECIAL_SPELL_SCALING:
		case BonusType::SPECIFIC_SPELL_DAMAGE:
		case BonusType::SPECIFIC_SPELL_RANGE:
		case BonusType::SPELL:
		case BonusType::OPENING_BATTLE_SPELL:
		case BonusType::SPELL_LIKE_ATTACK:
		case BonusType::CATAPULT:
		case BonusType::CATAPULT_EXTRA_SHOTS:
		case BonusType::HEALER:
		case BonusType::SPELLCASTER:
		case BonusType::ENCHANTER:
		case BonusType::SPELL_AFTER_ATTACK:
		case BonusType::SPELL_BEFORE_ATTACK:
		case BonusType::SINGLE_SPELL_POWER:
		case BonusType::SINGLE_SPELL_COST:
		case BonusType::SPELL_ARC:
		case BonusType::SPELL_SECOND_TARGET:
		case BonusType::SPELL_ECHO:
		case BonusType::BORROWED_SPELL:
		case BonusType::WEEKLY_OPENING_SPELL:
		case BonusType::KEPT_SPELL:
		case BonusType::SPECIFIC_SPELL_POWER:
		case BonusType::MORE_DAMAGE_FROM_SPELL:
		case BonusType::ADJACENT_SPELLCASTER:
		case BonusType::NOT_ACTIVE:
			return EntityTypeEnum::SPELL;

		case BonusType::GENERATE_RESOURCE:
		case BonusType::RESOURCES_CONSTANT_BOOST:
		case BonusType::RESOURCES_TOWN_MULTIPLYING_BOOST:
			return EntityTypeEnum::RESOURCE;

		default:
			return bonusSubtypeIsBuiltinIdentifier(type) ? EntityTypeEnum::CUSTOM : EntityTypeEnum::NONE;
	}
}

EntityTypeEnum bonusSubtypeEntityType(BonusType type, const std::string & identifier)
{
	if((type == BonusType::SPELL_DURATION || type == BonusType::SPELL_EFFECTIVENESS) && (identifier == "spellsHelpful" || identifier == "spellsHarmful"))
		return EntityTypeEnum::CUSTOM;
	return bonusSubtypeEntityType(type);
}

std::string entityTypeName(EntityTypeEnum entityType)
{
	switch(entityType)
	{
		case EntityTypeEnum::CUSTOM:        return "bonusSubtype";
		case EntityTypeEnum::SPELL:         return "spell";
		case EntityTypeEnum::CREATURE:      return "creature";
		case EntityTypeEnum::PRIMARY_SKILL: return "primarySkill";
		case EntityTypeEnum::TERRAIN:       return "terrain";
		case EntityTypeEnum::RESOURCE:      return "resource";
		case EntityTypeEnum::SPELL_SCHOOL:  return "spellSchool";
		case EntityTypeEnum::BONUS_TYPE:    return "bonus";
		case EntityTypeEnum::SCRIPT:        return "script";
		case EntityTypeEnum::FACTION:       return "faction";
		default:                           return {};
	}
}

BonusSubtypeID bonusSubtypeOf(EntityTypeEnum entityType, int32_t index)
{
	switch(entityType)
	{
		case EntityTypeEnum::CUSTOM:        return BonusCustomSubtype(index);
		case EntityTypeEnum::SPELL:         return SpellID(index);
		case EntityTypeEnum::CREATURE:      return CreatureID(index);
		case EntityTypeEnum::PRIMARY_SKILL: return PrimarySkill(index);
		case EntityTypeEnum::TERRAIN:       return TerrainId(index);
		case EntityTypeEnum::RESOURCE:      return GameResID(index);
		case EntityTypeEnum::SPELL_SCHOOL:  return SpellSchool(index);
		case EntityTypeEnum::BONUS_TYPE:    return BonusTypeID(index);
		case EntityTypeEnum::SCRIPT:        return ScriptID(index);
		case EntityTypeEnum::FACTION:       return FactionID(index);
		default:                           return BonusSubtypeID();
	}
}

BonusSubtypeID decodeBonusSubtype(BonusType type, const std::string & identifier)
{
	const auto entityType = bonusSubtypeEntityType(type, identifier);

	if(entityType == EntityTypeEnum::NONE)
		throw std::runtime_error("Bonus type " + LIBRARY->bth->bonusToString(type) + " has no subtypes!");

	auto resolved = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), entityTypeName(entityType), identifier);

	if(!resolved)
		throw std::runtime_error("Identifier '" + identifier + "' names no subtype of bonus " + LIBRARY->bth->bonusToString(type));

	return bonusSubtypeOf(entityType, *resolved);
}
