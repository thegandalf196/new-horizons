/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GuardStrength.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/modding/ModScope.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace horizons
{
namespace
{
struct AbilityName
{
	const char * name;
	BonusType type;
};

constexpr std::array<AbilityName, 8> ABILITIES{{
	{"shooter", BonusType::SHOOTER},
	{"flying", BonusType::FLYING},
	{"noRetaliation", BonusType::BLOCKS_RETALIATION},
	{"breath", BonusType::TWO_HEX_ATTACK_BREATH},
	{"moreRetaliation", BonusType::ADDITIONAL_RETALIATION},
	{"unlimitedRetaliation", BonusType::UNLIMITED_RETALIATIONS},
	{"extraAttack", BonusType::ADDITIONAL_ATTACK},
	{"caster", BonusType::SPELLCASTER},
}};

/// Health, damage, attack and defence in one figure: how long a creature lasts times how hard it hits.
double bodyOf(const CCreature & creature)
{
	const double damage = 0.5 * creature.getBaseDamageMin() + 0.5 * creature.getBaseDamageMax();
	const double attack = std::max(creature.getBaseMeleeAttack(), creature.getBaseRangedAttack());
	return std::sqrt(creature.getBaseHitPoints() * damage * (1 + 0.05 * attack) * (1 + 0.05 * creature.getBaseDefense()));
}
}

GuardStrength::GuardStrength(const JsonNode & node)
	: scale(node["scale"].Float())
	, body(node["body"].Float())
	, value(node["value"].Float())
{
	const auto & factors = node["abilities"];
	for(const auto & [name, type] : ABILITIES)
		if(const double factor = factors[name].Float(); factor > 0)
			abilities.push_back({type, factor});
	for(const auto & [name, factor] : node["creatures"].Struct())
		if(const auto creature = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "creature", name))
			remainder[CreatureID(*creature)] = factor.Float();
	unfitted = node["unfitted"]["factor"].Float();
	if(!LIBRARY->creh)
		return; // Tests read the settings without any creatures.
	for(const auto & creature : LIBRARY->creh->objects)
		table.push_back(creature ? workedOut(*creature) : 1);
}

double GuardStrength::of(const CCreature & creature) const
{
	const auto number = static_cast<size_t>(creature.getId().getNum());
	return number < table.size() ? table[number] : workedOut(creature);
}

double GuardStrength::workedOut(const CCreature & creature) const
{
	const double worth = creature.getAIValue();
	const double fight = bodyOf(creature);
	if(worth <= 0 || fight <= 0)
		return 1;
	double result = scale * std::pow(fight, body) * std::pow(worth, value);
	const auto * bonuses = creature.getBonusBearer();
	for(const auto & ability : abilities)
		if(bonuses->hasBonusOfType(ability.type))
			result *= ability.factor;
	const auto own = remainder.find(creature.getId());
	result *= own != remainder.end() ? own->second : unfitted;
	// The statistics of no creature the figures come from lead further away than this.
	return std::clamp(result, 0.25, 5.0);
}
}
