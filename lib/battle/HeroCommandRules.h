/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <optional>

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
	int magicResistanceBasisPoints = 0; ///< what Iron Discipline adds to Hold the Line
	bool operator==(const CommandValues &) const = default;
};

/// The most a command can give to this hero's army, with what perks and items add.
DLL_LINKAGE int finalCap(const JsonNode & rules, const CGHeroInstance & hero, HeroCommand command);
/// What a command gives after everything that adds to its formula's value `own`, and with its cap.
DLL_LINKAGE int finalPercent(const JsonNode & rules, const CGHeroInstance & hero, HeroCommand command,
	int own, int warcastPercent = 0);
/// Outside battle: what this stance would give and cost the hero's army when a battle begins in it, by the
/// rules that the hero carries or the game has. Empty when they have no such stance. In battle, ask
/// CBattleInfoCallback::battleGetCommandValues.
DLL_LINKAGE std::optional<CommandValues> standingStanceValues(const JsonNode & rules, const CGHeroInstance & hero,
	HeroCommand stance);
/// How much stronger the hero's army fights for its stance, as a factor on its strength: the better of
/// Hold the Line and Press the Attack, less the price. One while the hero has no stances.
DLL_LINKAGE double stanceStrength(const JsonNode & rules, const CGHeroInstance & hero);
}
