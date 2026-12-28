/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsElementalTides.h"
#include "NewHorizonsElementalAttunement.h"
#include "BattleAttackInfo.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "Unit.h"
#include "../CCreatureHandler.h"
#include "../bonuses/BonusList.h"
#include "../json/JsonNode.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include "../entities/hero/HomelandRegalia.h"
#include "../nativeRules/CompiledDevelopmentRules.h"
#include <algorithm>
#include <limits>

namespace newHorizonsElementalTides
{
namespace
{
constexpr std::string_view TIDES_STACKING_PREFIX = "new-horizons:elementalTides:";
constexpr std::array<std::string_view, PERK_COUNT> TIDES_PERK_SUFFIXES{
	"emberWake", "galeStrike", "riptide", "bedrock",
	"spiritCurrent", "confluence", "ebb", "swell",
	"phoenixTide", "lingeringTide"};

const BonusSourceID & tidesSkillSource()
{
	static const BonusSourceID source{SecondarySkill{SecondarySkill::decode(newHorizonsElementalAttunement::SKILL_ID)}};
	return source;
}

std::string tidesStacking(std::string_view name)
{
	return std::string(TIDES_STACKING_PREFIX) + std::string(name);
}

int tidesRank(const CGHeroInstance * hero)
{
	if(!usesTides(hero) || hero->getFactionID() != FactionID::CONFLUX || !hero->compiledDevelopment()->active())
		return 0;
	static const SecondarySkill skill(SecondarySkill::decode(newHorizonsElementalAttunement::SKILL_ID));
	const auto factionSkill = hero->compiledDevelopment()->factionSkill(FactionID::CONFLUX);
	return skill.hasValue() && factionSkill && *factionSkill == skill
		? std::clamp<int>(hero->getSecSkillLevel(skill), 0, 3) : 0;
}

bool tidesFamilyMember(CreatureID creature, const char * baseKey)
{
	const CreatureID base(CreatureID::decode(baseKey));
	const auto * type = creature.hasValue() ? creature.toCreature() : nullptr;
	return type && base.hasValue() && base.toCreature()
		&& (creature == base || base.toCreature()->isMyDirectOrIndirectUpgrade(type));
}

int tidesScaled(int value, int strength)
{
	return static_cast<int>(static_cast<int64_t>(value) * strength / 100);
}

Bonus tidesBonus(BonusType type, int value, std::string_view stackingKey, const char * name,
	BonusSubtypeID subtype = {}, BonusValueType valueType = BonusValueType::ADDITIVE_VALUE)
{
	Bonus bonus(BonusDuration::N_TURNS, type, BonusSource::SECONDARY_SKILL, value, tidesSkillSource(), subtype, valueType);
	bonus.turnsRemain = 1;
	bonus.stacking = tidesStacking(stackingKey);
	bonus.description.appendRawString(name);
	return bonus;
}

int waterSlowPercent(const Profile & profile)
{
	return Coefficients::waterSlowPercent[profile.rank] + (profile.regalia ? homelandRegalia::WATER_TIDE_PERCENT : 0);
}

void appendTideBundle(std::vector<Bonus> & result, const Profile & profile, CreatureID creature, Tide tide, int strength)
{
	if(strength <= 0)
		return;
	const auto key = tideKey(tide);
	const bool full = strength >= 100;
	const auto add = [&](BonusType type, int value, const char * name, BonusSubtypeID subtype = {},
		BonusValueType valueType = BonusValueType::ADDITIVE_VALUE)
	{
		const int scaled = tidesScaled(value, strength);
		if(scaled != 0)
			result.push_back(tidesBonus(type, scaled, key, name, subtype, valueType));
	};
	const int rank = profile.rank;
	switch(tide)
	{
		case Tide::FIRE:
			add(BonusType::GENERAL_DAMAGE_PREMY, Coefficients::fireDamagePercent[rank] + (profile.regalia ? homelandRegalia::TIDE_PERCENT : 0), "Fire Tide");
			break;
		case Tide::AIR:
			add(BonusType::STACKS_INITIATIVE, Coefficients::airInitiativePercent[rank] + (profile.regalia ? homelandRegalia::TIDE_PERCENT : 0), "Air Tide");
			add(BonusType::PRIMARY_SKILL, Coefficients::airAttack[rank], "Air Tide", BonusSubtypeID(PrimarySkill::ATTACK));
			add(BonusType::STACKS_SPEED, Coefficients::airSpeed[rank], "Air Tide");
			if(full && profile.has(Perk::GALE_STRIKE) && elementalFamily(creature) == familyMask(Tide::AIR))
				result.push_back(tidesBonus(BonusType::NO_DISTANCE_PENALTY, 1, key, "Gale Strike"));
			break;
		case Tide::WATER:
			add(BonusType::PRIMARY_SKILL, Coefficients::waterDefense[rank], "Water Tide", BonusSubtypeID(PrimarySkill::DEFENSE));
			break;
		case Tide::EARTH:
			add(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS,
				Coefficients::earthPhysicalReductionBasisPoints[rank] + (profile.regalia ? homelandRegalia::EARTH_TIDE_REDUCTION : 0), "Earth Tide");
			if(full)
				result.push_back(tidesBonus(BonusType::ADDITIONAL_RETALIATION, Coefficients::earthRetaliations,
					key, "Earth Tide"));
			break;
	}
	// The marker records the strength: on-hit effects, Bedrock and the
	// creature window read it. Equal stacking keeps only the strongest marker.
	result.push_back(tidesBonus(BonusType::NONE, strength, key, "Elemental Tide"));
}

int tidesConfluencePercent(const Profile & profile, CreatureID creature, int32_t round)
{
	if(!profile.has(Perk::CONFLUENCE))
		return 0;
	int completed = 0;
	const int maximumTides = Coefficients::confluenceMaximumPercent / Coefficients::confluencePercentPerTide;
	for(int32_t past = 1; past < round && completed < maximumTides; ++past)
		if(baseStrength(profile, creature, *tideForRound(past)) >= 100)
			++completed;
	return completed * Coefficients::confluencePercentPerTide;
}
}

std::string_view tideKey(Tide tide)
{
	switch(tide)
	{
		case Tide::FIRE: return "fire";
		case Tide::AIR: return "air";
		case Tide::WATER: return "water";
		case Tide::EARTH: return "earth";
	}
	return {};
}

std::string_view perkSuffix(Perk perk)
{
	return TIDES_PERK_SUFFIXES.at(static_cast<size_t>(perk));
}

bool usesTides(const JsonNode & rules)
{
	if(!rules.isStruct())
		return false;
	const auto found = rules.Struct().find(newHorizonsElementalAttunement::POLICY_KEY);
	return found != rules.Struct().end() && found->second.isStruct()
		&& found->second["version"].getType() == JsonNode::JsonType::DATA_INTEGER
		&& found->second["version"].Integer() == POLICY_VERSION;
}

bool usesTides(const CGHeroInstance * hero)
{
	return hero && usesTides(hero->getPerkState().getRules());
}

Profile captureProfile(const CGHeroInstance * hero)
{
	Profile result;
	result.rank = tidesRank(hero);
	if(result.rank == 0)
		return result;
	const std::string prefix = std::string(newHorizonsElementalAttunement::SKILL_ID) + ".";
	for(size_t index = 0; index < PERK_COUNT; ++index)
		result.perks[index] = hero->hasActivePerk(newHorizonsElementalAttunement::SKILL_ID,
			prefix + std::string(TIDES_PERK_SUFFIXES[index]));
	result.regalia = homelandRegalia::worn(hero);
	return result;
}

Profile unitProfile(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	const auto side = unit.unitSide(); // Army passives follow the original hero source.
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || !battle.getBattle())
		return {};
	return captureProfile(battle.getBattle()->getSideHero(side));
}

bool battleHasTides(const CBattleInfoCallback & battle)
{
	if(!battle.getBattle())
		return false;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		if(captureProfile(battle.getBattle()->getSideHero(side)).rank > 0)
			return true;
	return false;
}

uint8_t elementalFamily(CreatureID creature)
{
	return newHorizonsElementalAttunement::creatureFamilyMask(creature);
}

Rider riderKind(CreatureID creature)
{
	if(elementalFamily(creature) != 0)
		return Rider::ELEMENTAL;
	const auto * type = creature.hasValue() ? creature.toCreature() : nullptr;
	if(type && (type->getJsonKey() == "core:firebird" || type->getJsonKey() == "core:phoenix"))
		return Rider::BIRD;
	if(tidesFamilyMember(creature, "core:pixie") || tidesFamilyMember(creature, "new-horizons:wisp"))
		return Rider::SPIRIT;
	return Rider::NONE;
}

int baseStrength(const Profile & profile, CreatureID creature, Tide tide)
{
	if(profile.rank < 1 || profile.rank > 3)
		return 0;
	switch(riderKind(creature))
	{
		case Rider::ELEMENTAL: return elementalFamily(creature) == familyMask(tide) ? 100 : 0;
		case Rider::BIRD: return profile.has(Perk::PHOENIX_TIDE) ? 100 : 0;
		case Rider::SPIRIT: return profile.has(Perk::SPIRIT_CURRENT) ? 50 : 0;
		case Rider::NONE: return 0;
	}
	return 0;
}

std::vector<Bonus> roundBonuses(const Profile & profile, CreatureID creature, int32_t round)
{
	std::vector<Bonus> result;
	const auto tide = tideForRound(round);
	if(!tide || profile.rank < 1 || profile.rank > 3)
		return result;
	appendTideBundle(result, profile, creature, *tide, baseStrength(profile, creature, *tide));
	const bool firstTideStays = profile.regalia && round == 2;
	if(round >= 2 && (firstTideStays || profile.has(Perk::LINGERING_TIDE)))
	{
		// The previous tide lasts one more round at half of the strength it had, the first tide of a hero with the Regalia at all of it.
		const auto previous = *tideForRound(round - 1);
		appendTideBundle(result, profile, creature, previous, baseStrength(profile, creature, previous) / (firstTideStays ? 1 : 2));
	}
	const bool elementalLike = riderKind(creature) == Rider::ELEMENTAL
		|| (riderKind(creature) == Rider::BIRD && profile.has(Perk::PHOENIX_TIDE));
	if(elementalLike)
		if(const int confluence = tidesConfluencePercent(profile, creature, round); confluence > 0)
			result.push_back(tidesBonus(BonusType::GENERAL_DAMAGE_PREMY, confluence, "confluence", "Confluence"));
	if(profile.has(Perk::EBB) && riderKind(creature) == Rider::ELEMENTAL
		&& elementalFamily(creature) != familyMask(*tide))
	{
		result.push_back(tidesBonus(BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS,
			Coefficients::ebbReductionPercent * 100, "ebb", "Ebb"));
		result.push_back(tidesBonus(BonusType::SPELL_DAMAGE_REDUCTION, Coefficients::ebbReductionPercent,
			"ebb", "Ebb", BonusSubtypeID(SpellSchool::ANY)));
	}
	return result;
}

bool isTideBonus(const Bonus * bonus)
{
	return bonus && bonus->source == BonusSource::SECONDARY_SKILL && bonus->sid == tidesSkillSource()
		&& bonus->stacking.starts_with(TIDES_STACKING_PREFIX);
}

int ridingStrength(const battle::Unit & unit, Tide tide)
{
	const auto markers = unit.getBonusesOfType(BonusType::NONE);
	if(!markers)
		return 0;
	const auto stacking = tidesStacking(tideKey(tide));
	int strength = 0;
	for(const auto & bonus : *markers)
		if(isTideBonus(bonus.get()) && bonus->stacking == stacking)
			strength = std::max(strength, static_cast<int>(bonus->val));
	return strength;
}

std::optional<Tide> ridingTide(const battle::Unit & unit, int32_t round)
{
	std::optional<Tide> best;
	int bestStrength = 0;
	// Prefer the current tide on ties; a lingering tide is weaker.
	const auto current = tideForRound(round);
	for(const auto tide : CYCLE)
	{
		const int strength = ridingStrength(unit, tide);
		if(strength > bestStrength || (strength > 0 && strength == bestStrength && current == tide))
		{
			best = tide;
			bestStrength = strength;
		}
	}
	return best;
}

std::vector<Bonus> slowBonuses(int percent)
{
	std::vector<Bonus> result;
	if(percent <= 0)
		return result;
	Bonus speed(BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION, BonusType::STACKS_SPEED, BonusSource::OTHER, -percent,
		tidesSkillSource(), BonusSubtypeID(), BonusValueType::PERCENT_TO_ALL);
	speed.stacking = tidesStacking("slow");
	speed.description.appendRawString("Water Tide slow");
	Bonus initiative(BonusDuration::STACK_GETS_TURN, BonusType::STACKS_INITIATIVE, BonusSource::OTHER, -percent,
		tidesSkillSource());
	initiative.stacking = tidesStacking("slow");
	initiative.description.appendRawString("Water Tide slow");
	result.push_back(std::move(speed));
	result.push_back(std::move(initiative));
	return result;
}

std::vector<Bonus> emberWakeBonuses(int percent)
{
	std::vector<Bonus> result;
	if(percent <= 0)
		return result;
	Bonus defense(BonusDuration::STACK_GETS_TURN, BonusType::PRIMARY_SKILL, BonusSource::OTHER, -percent,
		tidesSkillSource(), BonusSubtypeID(PrimarySkill::DEFENSE), BonusValueType::PERCENT_TO_ALL);
	defense.stacking = tidesStacking("emberWake");
	defense.description.appendRawString("Ember Wake");
	result.push_back(std::move(defense));
	return result;
}

bool isTideDebuff(const Bonus * bonus)
{
	return bonus && bonus->source == BonusSource::OTHER && bonus->sid == tidesSkillSource()
		&& (bonus->duration & (BonusDuration::STACK_GETS_TURN | BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION
			| BonusDuration::STACK_ACTIVATION)) != 0 && bonus->stacking.starts_with(TIDES_STACKING_PREFIX);
}

HitEffects attackerHitEffects(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit & target)
{
	HitEffects result;
	if(attacker.unitSide() == target.unitSide() || !target.alive())
		return result;
	const auto profile = unitProfile(battle, attacker);
	if(profile.rank == 0)
		return result;
	if(const int water = ridingStrength(attacker, Tide::WATER); water > 0)
		result.slowPercent = tidesScaled(waterSlowPercent(profile), water);
	if(profile.has(Perk::EMBER_WAKE))
		if(const int fire = ridingStrength(attacker, Tide::FIRE); fire > 0)
			result.emberWakePercent = tidesScaled(Coefficients::emberWakeDefensePercent, fire);
	return result;
}

int riptidePercent(const CBattleInfoCallback & battle, const battle::Unit & defender, const battle::Unit & attacker)
{
	if(attacker.unitSide() == defender.unitSide() || !attacker.alive())
		return 0;
	const auto profile = unitProfile(battle, defender);
	if(!profile.has(Perk::RIPTIDE))
		return 0;
	const int water = ridingStrength(defender, Tide::WATER);
	return water > 0 ? tidesScaled(waterSlowPercent(profile), water) : 0;
}

int bedrockReductionPercent(const CBattleInfoCallback & battle, const BattleAttackInfo & info)
{
	if(!info.defender || !info.physicalDamage || !battle.getBattle())
		return 0;
	const auto tide = tideForRound(battle.battleGetRound());
	const auto side = info.defender->unitSide();
	// Only Bedrock heroes can protect; skip the adjacency scan otherwise.
	if(!tide || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		|| !captureProfile(battle.getBattle()->getSideHero(side)).has(Perk::BEDROCK))
		return 0;
	for(const auto * neighbour : battle.battleAdjacentUnits(info.defender))
		if(neighbour && neighbour->alive() && neighbour->unitId() != info.defender->unitId()
			&& neighbour->unitSide() == side && ridingStrength(*neighbour, Tide::EARTH) > 0)
			return Coefficients::bedrockPhysicalReductionPercent;
	return 0;
}

int64_t swellHitPoints(const Profile & profile, const battle::Unit & unit, int32_t round)
{
	const auto tide = tideForRound(round);
	if(!tide || !profile.has(Perk::SWELL) || !unit.alive()
		|| baseStrength(profile, unit.creatureId(), *tide) < 100)
		return 0;
	const int64_t total = static_cast<int64_t>(unit.getCount()) * unit.getMaxHealth();
	return std::min<int64_t>(std::numeric_limits<int32_t>::max(),
		total * Coefficients::swellMaximumHealthPercent / 100);
}

Bonus swellMarker(int64_t amount)
{
	return tidesBonus(BonusType::NONE, static_cast<int>(std::clamp<int64_t>(amount, 0, std::numeric_limits<int32_t>::max())),
		"swell", "Swell");
}

int64_t swellGranted(const battle::Unit & unit)
{
	const auto markers = unit.getBonusesOfType(BonusType::NONE);
	if(!markers)
		return 0;
	const auto stacking = tidesStacking("swell");
	int64_t granted = 0;
	for(const auto & bonus : *markers)
		if(isTideBonus(bonus.get()) && bonus->stacking == stacking)
			granted = std::max<int64_t>(granted, bonus->val);
	return granted;
}
}
