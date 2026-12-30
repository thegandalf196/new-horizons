/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ChampionClasses.h"

#include "CHeroClass.h"
#include "CHeroClassHandler.h"
#include "NewHorizonsRuleValidation.h"
#include "../../bonuses/Bonus.h"
#include "../../constants/NumericConstants.h"
#include "../../json/JsonBonus.h"

#include <set>

namespace newHorizonsHeroes
{
namespace
{
using detail::fields;
using detail::integer;
using detail::require;
using detail::resolve;

constexpr int MAXIMUM_LEVEL = 1000;
constexpr int HUNDREDTHS = 100;
constexpr auto WORN_ITEMS = "perWornItemUpTo";
constexpr auto LIMIT = "limit";

void validateClass(const JsonNode & node, const std::set<std::string> & notImplemented)
{
	fields(node, {"id", "nameTextId", "descriptionTextId", "icon", "bonuses", "values"});
	for(const auto * key : {"id", "nameTextId", "descriptionTextId", "icon"})
		require(node[key].isString() && !node[key].String().empty(), std::string("champion class ") + key);
	const auto & id = node["id"].String();
	const bool hasBonuses = !node["bonuses"].isNull();
	require(hasBonuses != !node["values"].isNull(), "either bonuses or values of " + id);
	const auto & rows = node[hasBonuses ? "bonuses" : "values"];
	require(rows.isStruct() && !rows.Struct().empty(), "passive of " + id);
	for(const auto & [key, row] : rows.Struct())
	{
		require(hasBonuses ? row["type"].isString() && integer(row["val"], -1000000, 1000000)
			: integer(row, 0, 1000000), "passive row " + key + " of " + id);
		require(!hasBonuses || row[WORN_ITEMS].isNull() || integer(row[WORN_ITEMS], 1, 1000), "worn items of " + id);
	}
	require(!hasBonuses || !notImplemented.contains(id), id + " has bonuses, so it is implemented");
}

std::set<std::string> validateHeader(const JsonNode & rules, const char * content)
{
	fields(rules, {"version", "level", "notImplemented", content});
	require(integer(rules["version"], 1, 1), "champion class version");
	require(integer(rules["level"], 2, MAXIMUM_LEVEL), "champion class level");
	require(rules["notImplemented"].isVector(), "champion classes not implemented");
	std::set<std::string> result;
	for(const auto & id : rules["notImplemented"].Vector())
		require(id.isString() && result.insert(id.String()).second, "champion class listed twice as not implemented");
	return result;
}

void validatePair(const JsonNode & pair, const std::set<std::string> & notImplemented, std::set<std::string> & ids)
{
	require(pair.isVector() && pair.Vector().size() == 2, "two champion classes for each hero class");
	for(const auto & entry : pair.Vector())
	{
		validateClass(entry, notImplemented);
		require(ids.insert(entry["id"].String()).second, "champion class used twice");
	}
}

/// What the description shows: resistances are kept in hundredths of a point, and "less" is said in words.
int shownAmount(const JsonNode & row)
{
	const auto & type = row["type"].String();
	const int amount = std::abs(static_cast<int>(row["val"].Integer()));
	return type == "RESISTANCE" || type == "RESISTANCE_PENETRATION" ? amount / HUNDREDTHS : amount;
}

/// The most that a row can reach, which the description shows as %limit%.
std::optional<int> shownLimit(const JsonNode & row)
{
	for(const auto * key : {WORN_ITEMS, "addInfo"})
		if(row[key].isNumber())
			return static_cast<int>(row[key].Integer());
	return std::nullopt;
}

std::shared_ptr<const Bonus> readBonus(const JsonNode & row, const std::string & nameTextID)
{
	JsonNode scoped = row;
	if(scoped.getModScope().empty())
		scoped.setModScope(ModScope::scopeGame(), true);
	const auto bonus = JsonUtils::parseBonus(scoped);
	require(bonus && bonus->type != BonusType::NONE, "bonus of " + nameTextID);
	bonus->source = BonusSource::CHAMPION_CLASS;
	bonus->sid = BonusSourceID();
	bonus->duration = BonusDuration::PERMANENT;
	bonus->description = MetaString::createFromTextID(nameTextID);
	return bonus;
}
}

MetaString ChampionClass::description() const
{
	auto result = MetaString::createFromTextID(descriptionTextID);
	for(const auto & [key, amount] : values)
		result.replaceTokenNumber("%" + key + "%", amount);
	if(!implemented)
	{
		result.appendRawString(" ");
		result.appendTextID("new-horizons.championClass.notImplemented");
	}
	return result;
}

std::vector<std::shared_ptr<Bonus>> ChampionClass::heroBonuses(int wornItems) const
{
	std::vector<std::shared_ptr<Bonus>> result;
	for(const auto & row : bonuses)
	{
		result.push_back(std::make_shared<Bonus>(*row.bonus));
		if(row.wornItemLimit > 0)
			result.back()->val *= std::clamp(wornItems, 0, row.wornItemLimit);
	}
	return result;
}

const ChampionClass * ChampionClassRules::find(const std::string & id) const
{
	const auto found = std::ranges::find(classes, id, &ChampionClass::id);
	return found == classes.end() ? nullptr : &*found;
}

void validateChampionClasses(const JsonNode & rules, bool requireAllClasses)
{
	if(rules.isNull())
		return;
	const auto notImplemented = validateHeader(rules, "classes");
	require(rules["classes"].isStruct(), "champion classes");
	std::set<std::string> ids;
	std::set<int> heroClasses;
	for(const auto & [key, pair] : rules["classes"].Struct())
	{
		require(heroClasses.insert(resolve(HeroClassID::entityType(), key)).second, "champion classes given twice for " + key);
		validatePair(pair, notImplemented, ids);
	}
	for(const auto & id : notImplemented)
		require(ids.contains(id), "unknown champion class " + id);
	if(requireAllClasses)
		for(const auto & heroClass : LIBRARY->heroclassesh->objects)
			if(heroClass)
				require(heroClasses.contains(heroClass->getIndex()), "missing champion classes of " + heroClass->getJsonKey());
}

JsonNode resolveChampionClasses(const JsonNode & rules, HeroClassID heroClass)
{
	const auto & classes = rules["classes"].Struct();
	const auto found = classes.find(HeroClassID::encode(heroClass.getNum()));
	if(found == classes.end())
		return JsonNode();
	JsonNode result;
	result["version"] = rules["version"];
	result["level"] = rules["level"];
	result["pair"] = found->second;
	auto & notImplemented = result["notImplemented"].Vector();
	for(const auto & id : rules["notImplemented"].Vector())
		for(const auto & entry : found->second.Vector())
			if(entry["id"].String() == id.String())
				notImplemented.push_back(id);
	return result;
}

void validateResolvedChampionClasses(const JsonNode & rules)
{
	if(rules.isNull())
		return;
	const auto notImplemented = validateHeader(rules, "pair");
	std::set<std::string> ids;
	validatePair(rules["pair"], notImplemented, ids);
	for(const auto & id : notImplemented)
		require(ids.contains(id), "unknown champion class " + id);
}

std::optional<ChampionClassRules> championClassRules(const JsonNode & rules)
{
	if(rules.isNull())
		return std::nullopt;
	validateResolvedChampionClasses(rules);
	ChampionClassRules result;
	result.level = static_cast<int>(rules["level"].Integer());
	const auto & notImplemented = rules["notImplemented"].Vector();
	for(size_t i = 0; i < result.classes.size(); ++i)
	{
		const auto & node = rules["pair"].Vector()[i];
		auto & entry = result.classes[i];
		entry.id = node["id"].String();
		entry.nameTextID = node["nameTextId"].String();
		entry.descriptionTextID = node["descriptionTextId"].String();
		entry.icon = node["icon"].String();
		entry.implemented = std::ranges::none_of(notImplemented, [&entry](const JsonNode & id) { return id.String() == entry.id; });
		for(const auto & [key, amount] : node["values"].Struct())
			entry.values[key] = static_cast<int>(amount.Integer());
		for(const auto & [key, row] : node["bonuses"].Struct())
		{
			entry.values[key] = shownAmount(row);
			if(const auto limit = shownLimit(row))
				entry.values[LIMIT] = *limit;
			entry.bonuses.push_back({readBonus(row, entry.nameTextID), static_cast<int>(row[WORN_ITEMS].Integer())});
		}
	}
	return result;
}
}
