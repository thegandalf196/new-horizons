/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NativeDamageFacts.h"
#include "NativePreparedBonuses.h"
#include "IDamageCalculatorScript.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusParameters.h"
#include "../GameLibrary.h"
#include "../CCreatureHandler.h"
#include "../battle/NewHorizonsCartEffects.h"

namespace nativeDamage
{
namespace
{
using Query = std::pair<CSelector, std::string>;

Query typeQuery(BonusType type)
{
	return {Selector::type()(type), "type_" + std::to_string(static_cast<int>(type))};
}

Query subtypeSourceQuery(BonusType type, BonusSubtypeID subtype, BonusSource source)
{
	return {Selector::typeSubtype(type, subtype).And(Selector::sourceTypeSel(source)),
		"type_" + std::to_string(static_cast<int>(type)) + "_" + std::to_string(subtype.getNum())
			+ "_source_" + std::to_string(static_cast<int>(source))};
}

const Query & rangedQuery(BonusType type, bool shooting)
{
	static const auto queries = []
	{
		std::array<Query, 6> result;
		const std::array types{BonusType::ENEMY_DEFENCE_REDUCTION,
			BonusType::ENEMY_ATTACK_REDUCTION, BonusType::GENERAL_ATTACK_REDUCTION};
		for(size_t i = 0; i < types.size(); ++i)
			for(size_t range = 0; range < 2; ++range)
			{
				auto [selector, key] = typeQuery(types[i]);
				result[i * 2 + range] = {preparedRangeSelector(types[i], range != 0), key + (range ? "_ranged" : "_melee")};
			}
		return result;
	}();
	const size_t index = type == BonusType::ENEMY_DEFENCE_REDUCTION ? 0
		: type == BonusType::ENEMY_ATTACK_REDUCTION ? 1 : 2;
	return queries[index * 2 + (shooting ? 1 : 0)];
}

double rangedValue(const battle::Unit & unit, const UnitFacts & facts, BonusType type, bool shooting)
{
	if(!facts.has(type)) return 0;
	const auto & [selector, key] = rangedQuery(type, shooting);
	return unit.valOfBonuses(selector, key);
}

void presence(const battle::Unit & unit, UnitFacts & facts)
{
	const auto bonuses = unit.getAllBonuses(Selector::all, "all");
	for(const auto & bonus : *bonuses)
	{
		const auto index = static_cast<size_t>(bonus->type);
		if(index < bonusTypeCount) facts.bonuses[index] = true;
	}
}

void value(const battle::Unit & unit, UnitFacts & facts, BonusType type)
{
	if(facts.has(type)) facts.values[static_cast<size_t>(type)] = unit.valOfBonuses(type);
}

std::string creatureKey(const battle::Unit & unit)
{
	return unit.creatureId().toEntity(LIBRARY)->getJsonKey();
}

void captureBase(const DamageAttackInfo & info, Facts & facts)
{
	const auto & unit = *info.attacker;
	auto & attacker = facts.attacker;
	value(unit, attacker, BonusType::ALWAYS_MAXIMUM_DAMAGE);
	value(unit, attacker, BonusType::ALWAYS_MINIMUM_DAMAGE);
	attacker.minDamage = unit.getMinDamage(info.shooting);
	attacker.maxDamage = unit.getMaxDamage(info.shooting);
	if(attacker.minDamage > attacker.maxDamage)
	{
		attacker.creatureKey = creatureKey(unit);
		std::ostringstream error;
		error << "creature " << attacker.creatureKey << " has minimal damage (" << attacker.minDamage
			<< ") greater than maximal damage (" << attacker.maxDamage << ")";
		throw std::runtime_error(error.str());
	}
	if(attacker.has(BonusType::SIEGE_WEAPON))
	{
		attacker.turret = unit.isTurret();
		if(!attacker.turret && info.machineBaseDamage <= 0 && info.siegeSkillMultiplier <= 0)
		{
			static const auto artifact = subtypeSourceQuery(BonusType::PRIMARY_SKILL, PrimarySkill::ATTACK, BonusSource::ARTIFACT);
			static const auto base = subtypeSourceQuery(BonusType::PRIMARY_SKILL, PrimarySkill::ATTACK, BonusSource::HERO_BASE_SKILL);
			facts.heroArtifactAttack = unit.valOfBonuses(artifact.first, artifact.second);
			facts.heroBaseAttack = unit.valOfBonuses(base.first, base.second);
		}
	}
	attacker.count = unit.getCount();
}

void captureAttackDefense(const DamageAttackInfo & info, Facts & facts)
{
	const auto & attacker = *info.attacker;
	const auto & defender = *info.defender;
	facts.attacker.attack = attacker.getAttack(info.shooting);
	value(attacker, facts.attacker, BonusType::IN_FRENZY);
	if(facts.attacker.value(BonusType::IN_FRENZY) != 0)
	{
		facts.attacker.defense = attacker.getDefense(info.shooting)
			+ (info.physicalDamage ? attacker.valOfBonuses(BonusType::PHYSICAL_DEFENSE) : 0);
		facts.defenderDefenseReduction = rangedValue(defender, facts.defender, BonusType::ENEMY_DEFENCE_REDUCTION, info.shooting);
	}
	if(facts.defender.has(BonusType::KING))
	{
		const auto slayer = attacker.getBonusesOfType(BonusType::SLAYER);
		if(!slayer->empty())
		{
			facts.hasSlayer = true;
			const auto & first = slayer->front();
			facts.slayerMastery = first->parameters ? first->parameters->toNumber() : 0;
			value(defender, facts.defender, BonusType::KING);
			facts.slayerValue = first->val;
		}
	}
	facts.defenderAttackReduction = rangedValue(defender, facts.defender, BonusType::ENEMY_ATTACK_REDUCTION, info.shooting);
	if(!facts.defender.has(BonusType::IN_FRENZY))
	{
		facts.defender.defense = defender.getDefense(info.shooting)
			+ (info.physicalDamage ? defender.valOfBonuses(BonusType::PHYSICAL_DEFENSE) : 0);
		facts.attackerDefenseReduction = rangedValue(attacker, facts.attacker, BonusType::ENEMY_DEFENCE_REDUCTION, info.shooting);
	}
}

void captureOrdinaryFactors(const CBattleInfoCallback & battle, const DamageAttackInfo & info, Facts & facts)
{
	const auto & attacker = *info.attacker;
	const auto & defender = *info.defender;
	if(facts.attacker.has(BonusType::PERCENTAGE_DAMAGE_BOOST))
		facts.damageBoost = attacker.valOfBonuses(BonusType::PERCENTAGE_DAMAGE_BOOST,
			info.shooting ? BonusCustomSubtype::damageTypeRanged : BonusCustomSubtype::damageTypeMelee);
	value(attacker, facts.attacker, BonusType::GENERAL_DAMAGE_PREMY);
	value(attacker, facts.attacker, BonusType::GENERAL_DAMAGE_PREMY_PERMILLE);
	if(info.chargeDistance > 0 && !facts.defender.has(BonusType::CHARGE_IMMUNITY))
		value(attacker, facts.attacker, BonusType::JOUSTING);
	if(info.doubleDamage)
	{
		facts.attacker.creatureKey = creatureKey(attacker);
		if(facts.attacker.has(BonusType::BONUS_DAMAGE_PERCENTAGE))
			facts.doubleDamageBonus = attacker.valOfBonuses(BonusType::BONUS_DAMAGE_PERCENTAGE, attacker.creatureId());
	}
	if(facts.attacker.has(BonusType::HATE))
	{
		facts.defender.creatureKey = creatureKey(defender);
		facts.hatedCreature = attacker.valOfBonuses(BonusType::HATE, defender.creatureId());
		// Elemental Prism: the opposing Elemental family's hatred of a protected Elemental is suppressed in part.
		if(facts.hatedCreature > 0 && newHorizonsCartEffects::prismElemental(attacker))
			if(const int prism = defender.cartPassives().vulnerabilitySuppressionBasisPoints; prism > 0)
				facts.hatedCreature = facts.hatedCreature * (10000 - std::min(10000, prism)) / 10000.0;
	}
	captureRangePenalties(battle, info, facts);
	facts.attackerAttackReduction = rangedValue(attacker, facts.attacker, BonusType::GENERAL_ATTACK_REDUCTION, info.shooting);
	if(info.shooting) value(attacker, facts.attacker, BonusType::FORGETFULL);
	if(facts.defender.has(BonusType::GENERAL_DAMAGE_REDUCTION))
	{
		static const auto petrified = subtypeSourceQuery(BonusType::GENERAL_DAMAGE_REDUCTION,
			BonusCustomSubtype::damageTypeAll, BonusSource::SPELL_EFFECT);
		facts.petrification = defender.valOfBonuses(petrified.first, petrified.second);
	}
}

/// The hero of the attacker has cast a spell in this round with its own action.
int castRoundDamage(const CBattleInfoCallback & battle, const battle::Unit & attacker)
{
	const auto side = attacker.unitSide();
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || !battle.getBattle())
		return 0;
	return battle.getBattle()->getWisdomCombatState(side).castInRound(battle.battleGetRound())
		? attacker.valOfBonuses(BonusType::CAST_ROUND_DAMAGE) : 0;
}

/// What the attacker's owner opened on the defender with a spell.
int spellWound(const battle::Unit & defender, PlayerColor attackersOwner)
{
	int result = 0;
	const auto wounds = defender.getBonusesOfType(BonusType::SPELL_WOUND);
	for(const auto & wound : *wounds)
		if(wound->spellCasterOwner == attackersOwner)
			result = std::max(result, wound->val);
	return result;
}

void captureAdditionalFactors(const CBattleInfoCallback & battle, const DamageAttackInfo & info, Facts & facts)
{
	const auto & attacker = *info.attacker;
	const auto & defender = *info.defender;
	value(defender, facts.defender, BonusType::LEVEL_SPELL_IMMUNITY);
	if(facts.defender.value(BonusType::LEVEL_SPELL_IMMUNITY) >= 5 || facts.defender.has(BonusType::MIND_IMMUNITY))
		facts.attacker.creatureKey = creatureKey(attacker);
	value(defender, facts.defender, BonusType::VULNERABLE_FROM_BACK);
	if(facts.defender.value(BonusType::VULNERABLE_FROM_BACK) != 0)
		facts.toReverse = battle.isToReverse(&attacker, &defender, info.attackerHex, info.defenderHex);
	if(facts.attacker.has(BonusType::HATES_TRAIT))
	{
		const auto hates = attacker.getBonusesOfType(BonusType::HATES_TRAIT);
		BonusList matched;
		for(const auto & hate : *hates)
		{
			const auto type = static_cast<BonusType>(BonusTypeID::decode(hate->subtype.toString()));
			if(defender.hasBonusOfType(type)) matched.push_back(hate);
		}
		facts.hatedTraits = matched.totalValue();
	}
	if(facts.attacker.has(BonusType::HATES_FACTION))
		facts.hatedFaction = attacker.valOfBonuses(BonusType::HATES_FACTION, BonusSubtypeID(defender.getFactionID()));
	if(facts.attacker.has(BonusType::HATES_LEVEL))
		facts.hatedLevel = attacker.valOfBonuses(BonusType::HATES_LEVEL, BonusSubtypeID(BonusCustomSubtype::creatureLevel(defender.creatureLevel())));
	if(facts.attacker.has(BonusType::HATES_DEPLETED) && int64_t{defender.getCount()} * 2 < defender.unitBaseAmount())
		facts.hatedDepleted = attacker.valOfBonuses(BonusType::HATES_DEPLETED);
	if(facts.attacker.has(BonusType::CAST_ROUND_DAMAGE))
		facts.heroSpells += castRoundDamage(battle, attacker);
	if(facts.defender.has(BonusType::SPELL_WOUND))
		facts.heroSpells += spellWound(defender, battle.battleGetOwner(&attacker));
	if(attacker.isTurret() && facts.defender.has(BonusType::FORTIFICATION_DAMAGE_RECEIVED))
		facts.fortification = defender.valOfBonuses(BonusType::FORTIFICATION_DAMAGE_RECEIVED);
	if(facts.attacker.has(BonusType::REVENGE))
	{
		facts.attacker.maxHealth = attacker.getMaxHealth();
		facts.attacker.baseAmount = attacker.unitBaseAmount();
		facts.attacker.availableHealth = static_cast<double>(attacker.getAvailableHealth());
	}
}
}

void captureRangePenalties(const CBattleInfoCallback & battle, const DamageAttackInfo & info, Facts & facts)
{
	if(info.shooting && !info.archeryAdjacentRangedTarget)
		facts.distancePenalty = battle.battleHasDistancePenalty(info.attacker, info.attackerHex, info.defenderHex);
	if(info.shooting && !info.archeryIgnoreObstaclePenalty && !info.archeryHighArc)
		facts.wallPenalty = battle.battleHasWallPenalty(info.attacker, info.attackerHex, info.defenderHex);
}

std::optional<PreparedUnit> prepareUnit(const battle::Unit & unit, bool shooting)
{
	const auto effective = unit.getAllBonuses(Selector::all, "all");
	auto prepared = prepareOwnedBonuses(*effective, PreparedUnit{}, 0, shooting);
	if(!prepared) return {};
	auto result = std::move(*prepared);
	auto & facts = result.unit;
	facts.minDamage = unit.getMinDamage(shooting);
	facts.maxDamage = unit.getMaxDamage(shooting);
	if(facts.minDamage > facts.maxDamage) return {};
	facts.count = unit.getCount();
	facts.attack = unit.getAttack(shooting);
	facts.defense = unit.getDefense(shooting);
	result.cartAttack = unit.cartPassives().attack;
	facts.firstHealth = unit.getFirstHPleft();
	facts.maxHealth = unit.getMaxHealth();
	facts.phantomIntegrity = static_cast<double>(unit.getPhantomIntegrity());
	// Forecast health transitions refresh these same existing observations.
	facts.baseAmount = unit.unitBaseAmount();
	facts.availableHealth = static_cast<double>(unit.getAvailableHealth());
	facts.shooter = unit.isShooter();
	facts.creatureKey = creatureKey(unit);
	return result;
}

Facts capturePrepared(const CBattleInfoCallback & battle, const DamageAttackInfo & info,
	const PreparedUnit & attacker, const PreparedUnit & defender)
{
	Facts facts;
	facts.attacker = attacker.unit;
	facts.defender = defender.unit;
	facts.attacker.defense = info.physicalDamage
		? attacker.unit.defense + attacker.physicalDefense : attacker.unit.defense;
	facts.defender.defense = defender.unit.has(BonusType::IN_FRENZY) ? 0
		: defender.unit.defense + (info.physicalDamage ? defender.physicalDefense : 0);
	facts.defenderDefenseReduction = attacker.unit.value(BonusType::IN_FRENZY) != 0
		? defender.enemyDefenseReduction : 0;
	facts.attackerDefenseReduction = defender.unit.has(BonusType::IN_FRENZY)
		? 0 : attacker.enemyDefenseReduction;
	facts.defenderAttackReduction = defender.enemyAttackReduction;
	facts.attackerAttackReduction = attacker.attackReduction;
	facts.damageBoost = attacker.damageBoost;
	facts.petrification = defender.petrification;
	facts.physicalProtection = capturePhysicalProtection(info,
		facts.defender.has(BonusType::GENERAL_DAMAGE_REDUCTION),
		facts.defender.has(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS));
	captureRangePenalties(battle, info, facts);
	if(facts.defender.value(BonusType::VULNERABLE_FROM_BACK) != 0)
		facts.toReverse = battle.isToReverse(info.attacker, info.defender, info.attackerHex, info.defenderHex);
	// Fresh capture only observes these conditional values when they can apply.
	if(info.chargeDistance <= 0 || facts.defender.has(BonusType::CHARGE_IMMUNITY))
		facts.attacker.values[static_cast<size_t>(BonusType::JOUSTING)] = 0;
	if(!info.shooting)
		facts.attacker.values[static_cast<size_t>(BonusType::FORGETFULL)] = 0;
	return facts;
}

Facts capture(const CBattleInfoCallback & battle, const DamageAttackInfo & info)
{
	Facts facts;
	presence(*info.attacker, facts.attacker);
	presence(*info.defender, facts.defender);
	captureBase(info, facts);
	if(info.luckyStrike && (info.newHorizonsFinalLuck || info.sylvanLuckyStrikeTotalPercent <= 0))
		value(*info.attacker, facts.attacker, BonusType::LUCKY_STRIKE_DAMAGE_PERCENTAGE);
	facts.defender.phantomIntegrity = static_cast<double>(info.defender->getPhantomIntegrity());
	facts.physicalProtection = capturePhysicalProtection(info,
		facts.defender.has(BonusType::GENERAL_DAMAGE_REDUCTION), facts.defender.has(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS));
	captureAttackDefense(info, facts);
	captureOrdinaryFactors(battle, info, facts);
	captureAdditionalFactors(battle, info, facts);
	value(*info.defender, facts.defender, BonusType::DAMAGE_RECEIVED_CAP);
	if(facts.defender.value(BonusType::DAMAGE_RECEIVED_CAP) > 0)
		facts.defender.maxHealth = info.defender->getMaxHealth();
	if(facts.defender.phantomIntegrity <= 0) facts.defender.firstHealth = info.defender->getFirstHPleft();
	if(facts.defender.phantomIntegrity <= 0) facts.defender.maxHealth = info.defender->getMaxHealth();
	facts.defender.count = info.defender->getCount();
	return facts;
}
}
