/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CGHeroInstance;
class JsonNode;
enum class HeroCommand : int8_t;

/// The rules data of stances and Orders (combat.heroCommands, ruleset 5), as captured by the battle.
namespace heroCommands
{
/// Whether heroes can choose stances and Orders under these rules.
DLL_LINKAGE bool enabled(const JsonNode & rules);
/// {base, attack, defense, cap}: base plus so much for each point of the hero's Attack and Defense.
/// heroCommands::coefficient reads it for a hero.
DLL_LINKAGE const JsonNode & percentFormula(const JsonNode & rules, HeroCommand command);
/// The most that the formula can give, before what perks and items add.
DLL_LINKAGE int percentCap(const JsonNode & rules, HeroCommand command);
/// What a stance costs its army; 0 for an Order.
DLL_LINKAGE int pricePercent(const JsonNode & rules, HeroCommand command);
/// What the hero's perks and items add to a command, to its value and its cap alike.
DLL_LINKAGE int addedPercent(const JsonNode & rules, const CGHeroInstance & hero, HeroCommand command);
/// Throws for data that ruleset 5 does not allow.
DLL_LINKAGE void validateStanceRules(const JsonNode & rules);

/// A command's numbers for one hero and one stack, as they apply.
struct DLL_LINKAGE CommandValues
{
	int percent = 0; ///< what the command gives, with the hero's perks, items and the strength of this issue
	int cap = 0; ///< the most it can give to this hero's army
	int pricePercent = 0; ///< what a stance costs; 0 for an Order
	bool operator==(const CommandValues &) const = default;
};
}
