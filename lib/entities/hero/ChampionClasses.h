/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../constants/EntityIdentifiers.h"
#include "../../texts/MetaString.h"
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class JsonNode;
struct Bonus;

namespace newHorizonsHeroes
{
/// One of the two classes between which a hero chooses at the champion level, with its passive.
struct DLL_LINKAGE ChampionClass
{
	std::string id;
	std::string nameTextID;
	std::string descriptionTextID;
	/// The picture of this class, without its size: see the client's championClassPresentation.
	std::string icon;
	/// The amounts that the description names, by the key of their row.
	std::map<std::string, int> values;
	std::vector<std::shared_ptr<const Bonus>> bonuses;
	/// False while the class is on the rules' list "notImplemented".
	bool implemented = true;

	/// The passive in full words, with its amounts taken from the rules.
	MetaString description() const;
	/// New copies for a hero who has this class.
	std::vector<std::shared_ptr<Bonus>> heroBonuses() const;
};

/// The champion classes of one base class.
struct DLL_LINKAGE ChampionClassRules
{
	int level = 0;
	std::array<ChampionClass, 2> classes;

	const ChampionClass * find(const std::string & id) const;
};

/// The rules of every base class, as the world captures them. Checks the shape, not the bonus rows.
DLL_LINKAGE void validateChampionClasses(const JsonNode & rules, bool requireAllClasses);
/// The rules of one base class, or null when it has none.
DLL_LINKAGE JsonNode resolveChampionClasses(const JsonNode & rules, HeroClassID heroClass);
DLL_LINKAGE void validateResolvedChampionClasses(const JsonNode & rules);
/// Expects the result of resolveChampionClasses.
DLL_LINKAGE std::optional<ChampionClassRules> championClassRules(const JsonNode & rules);
}
