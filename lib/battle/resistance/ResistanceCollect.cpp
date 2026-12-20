/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceCollect.h"
#include "ResistanceValue.h"

#include "../../CCreatureHandler.h"
#include "../../CSkillHandler.h"
#include "../../GameLibrary.h"
#include "../../bonuses/Bonus.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/IBonusBearer.h"
#include "../../entities/artifact/CArtHandler.h"
#include "../../entities/hero/CHero.h"
#include "../../entities/hero/CHeroHandler.h"
#include "../../json/JsonNode.h"
#include "../../spells/CSpellHandler.h"
#include "../../texts/CGeneralTextHandler.h"
#include "../../texts/MetaString.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
const char * resistanceSubtypeIdentifier(Kind kind)
{
	switch(kind)
	{
	case Kind::MELEE: return "resistanceMelee";
	case Kind::RANGED: return "resistanceRanged";
	default: return "resistanceMagic";
	}
}

/// The bonuses of one kind as the bonus system selects them. The caching key
/// is the one IBonusBearer::getBonusesOfType builds, held here so that a hit
/// formats no string.
TConstBonusListPtr resistanceBonuses(const IBonusBearer & bearer, BonusType type, Kind kind)
{
	struct Query
	{
		CSelector selector;
		std::string key;
	};
	static const auto queries = []
	{
		std::array<std::array<Query, 3>, 2> result;
		for(size_t penetration = 0; penetration < result.size(); ++penetration)
		{
			const auto queried = penetration ? BonusType::RESISTANCE_PENETRATION : BonusType::RESISTANCE;
			for(size_t index = 0; index < result[penetration].size(); ++index)
			{
				const auto subtype = subtypeFor(static_cast<Kind>(index));
				result[penetration][index] = {Selector::typeSubtype(queried, subtype),
					"type_" + std::to_string(static_cast<int>(queried)) + "_" + std::to_string(subtype.getNum())};
			}
		}
		return result;
	}();
	const auto & query = queries[type == BonusType::RESISTANCE_PENETRATION ? 1 : 0][std::min<size_t>(static_cast<size_t>(kind), 2)];
	return bearer.getBonuses(query.selector, query.key);
}

int64_t countedResistanceSum(const IBonusBearer & bearer, BonusType type, Kind kind)
{
	int64_t sum = 0;
	// Held for the loop: the list must not die with the temporary handle.
	const auto bonuses = resistanceBonuses(bearer, type, kind);
	for(const auto & bonus : *bonuses)
	{
		if(isCounted(*bonus))
			sum += bonus->val;
	}
	return sum;
}

std::vector<Source> resistanceBonusSources(const IBonusBearer & bearer, BonusType type, Kind kind)
{
	std::vector<Source> result;
	const auto bonuses = resistanceBonuses(bearer, type, kind);
	result.reserve(bonuses->size());
	for(const auto & bonus : *bonuses)
	{
		if(isCounted(*bonus))
			result.push_back({bonus->source, bonus->sid, sourceLabel(*bonus), bonus->val, false});
	}
	return result;
}

/// True when the source id names an entity the handler holds. An empty id, an
/// id of another entity type and a number outside the handler are all false.
template<typename Id, typename Handler>
bool resistanceSourceIsKnown(const BonusSourceID & id, const Handler & handler)
{
	const auto number = id.as<Id>().getNum();
	return number >= 0 && static_cast<size_t>(number) < handler.size();
}

/// An ability is written "{Name}\nWhat it does": its name is the title. A
/// description without a title names the source with its first line.
std::string resistanceAbilityName(const std::string & description)
{
	if(description.size() > 2 && description.front() == '{')
	{
		const auto close = description.find('}');
		if(close != std::string::npos && close > 1)
			return description.substr(1, close - 1);
	}
	return description.substr(0, description.find('\n'));
}

void appendSituationalResistance(std::vector<Source> & sources, std::vector<Source> && situational)
{
	for(auto & source : situational)
	{
		source.situational = true;
		sources.push_back(std::move(source));
	}
}
}

BonusSubtypeID subtypeFor(Kind kind)
{
	// The identifiers of the same name are registered with these numbers.
	return BonusCustomSubtype(static_cast<int32_t>(kind));
}

std::string descriptionTextId(Kind kind)
{
	return std::string("core.bonus.RESISTANCE.description.bonusSubtype.") + resistanceSubtypeIdentifier(kind);
}

std::string sourceLabel(const Bonus & bonus)
{
	if(!bonus.description.empty())
		return resistanceAbilityName(bonus.description.toString(LIBRARY->generaltexth.get()));

	MetaString text;
	switch(bonus.source)
	{
	case BonusSource::ARTIFACT:
		if(resistanceSourceIsKnown<ArtifactID>(bonus.sid, *LIBRARY->arth))
			text.appendName(bonus.sid.as<ArtifactID>());
		break;
	case BonusSource::SPELL_EFFECT:
		if(resistanceSourceIsKnown<SpellID>(bonus.sid, *LIBRARY->spellh))
			text.appendName(bonus.sid.as<SpellID>());
		break;
	case BonusSource::CREATURE_ABILITY:
		if(resistanceSourceIsKnown<CreatureID>(bonus.sid, *LIBRARY->creh))
			text.appendNamePlural(bonus.sid.as<CreatureID>());
		break;
	case BonusSource::SECONDARY_SKILL:
		if(resistanceSourceIsKnown<SecondarySkill>(bonus.sid, *LIBRARY->skillh))
			text.appendTextID(bonus.sid.as<SecondarySkill>().toEntity(LIBRARY)->getNameTextID());
		break;
	case BonusSource::HERO_SPECIAL:
		if(resistanceSourceIsKnown<HeroTypeID>(bonus.sid, *LIBRARY->heroh))
			text.appendTextID(bonus.sid.as<HeroTypeID>().toEntity(LIBRARY)->getNameTextID());
		break;
	default:
		break;
	}
	return text.empty() ? std::string() : text.toString(LIBRARY->generaltexth.get());
}

std::string contractViolation(BonusValueType valueType, BonusLimitEffect effectRange)
{
	if(valueType != BonusValueType::ADDITIVE_VALUE)
		return "a Resistance bonus must have the value type ADDITIVE_VALUE: sources add up in basis points and nothing else is counted";
	if(effectRange != BonusLimitEffect::NO_LIMIT)
		return "a Resistance bonus must not have an effect range: its subtype already names melee, ranged or magic";
	return {};
}

bool isCounted(const Bonus & bonus)
{
	return bonus.valType == BonusValueType::ADDITIVE_VALUE && bonus.effectRange == BonusLimitEffect::NO_LIMIT;
}

int64_t rawBasisPointsOf(const IBonusBearer & bearer, Kind kind)
{
	return countedResistanceSum(bearer, BonusType::RESISTANCE, kind);
}

int32_t effectiveBasisPointsOf(const IBonusBearer & bearer, Kind kind)
{
	return effectiveBasisPoints(rawBasisPointsOf(bearer, kind));
}

int32_t penetrationBasisPointsOf(const IBonusBearer * dealer, Kind kind, const Rules & rules, int64_t situationalBasisPoints)
{
	const int64_t raw = situationalBasisPoints + (dealer ? countedResistanceSum(*dealer, BonusType::RESISTANCE_PENETRATION, kind) : 0);
	return static_cast<int32_t>(std::clamp<int64_t>(raw, 0, std::clamp(rules.penetrationCapBasisPoints, 0, EFFECTIVE_CAP_BASIS_POINTS)));
}

int32_t usedBasisPointsOf(const IBonusBearer & bearer, Kind kind, int32_t penetrationBasisPoints, int64_t situationalBasisPoints)
{
	return usedBasisPoints(effectiveBasisPoints(rawBasisPointsOf(bearer, kind) + situationalBasisPoints), penetrationBasisPoints);
}

std::vector<Source> collect(const IBonusBearer & bearer, Kind kind)
{
	return resistanceBonusSources(bearer, BonusType::RESISTANCE, kind);
}

Rules Rules::fromCapturedRules(const JsonNode & magicRules)
{
	Rules result;
	const auto & cap = magicRules["resistance"]["penetrationCapBasisPoints"];
	if(cap.isNumber())
		result.penetrationCapBasisPoints = static_cast<int32_t>(std::clamp<double>(cap.Float(), 0, EFFECTIVE_CAP_BASIS_POINTS));
	return result;
}

Penetration collectPenetration(const IBonusBearer * dealer, Kind kind, const Rules & rules, std::vector<Source> situational)
{
	Penetration result;
	if(dealer)
		result.sources = resistanceBonusSources(*dealer, BonusType::RESISTANCE_PENETRATION, kind);
	appendSituationalResistance(result.sources, std::move(situational));
	result.rawBasisPoints = rawBasisPoints(result.sources);
	result.appliedBasisPoints = static_cast<int32_t>(std::clamp<int64_t>(result.rawBasisPoints, 0,
		std::clamp(rules.penetrationCapBasisPoints, 0, EFFECTIVE_CAP_BASIS_POINTS)));
	return result;
}

Breakdown resolveFor(const IBonusBearer & bearer, Kind kind, const Penetration & penetration, std::vector<Source> situational)
{
	auto sources = collect(bearer, kind);
	appendSituationalResistance(sources, std::move(situational));
	return resolve(kind, std::move(sources), penetration.appliedBasisPoints);
}

Breakdown displayed(const IBonusBearer & bearer, Kind kind)
{
	return resolve(kind, collect(bearer, kind));
}
}

VCMI_LIB_NAMESPACE_END
