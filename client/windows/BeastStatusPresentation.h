/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <string>
#include <vector>
namespace battle { class Unit; }
struct Bonus;
/// Creature-window rows for what the Handling of Hazardous Beasts abilities keep in hidden
/// battle records: an infested stack ("Infested", with the brood growing in it and Leeching
/// Parasites' bleed) and a Wyvern clutch about to hatch.
/// The records themselves stay hidden; each state shows as one row.
namespace beastStatusPresentation
{
struct Row
{
	std::string text; ///< "{Title}\nshort text", as a card shows it
	std::string image;
	std::string help;
};
std::vector<Row> rows(const battle::Unit & unit);
/// The current state of a once-per-battle or capped ability, for its ability card in battle:
/// Cannibalism able to regain anything, Caudal Autotomy ready or used, Oviposition hatched so far
/// of its limit. Empty otherwise.
std::string abilityState(const battle::Unit & unit, const Bonus & ability);
/// Hover text of Cannibalism's action: "Devour <creature>: restores N Health, M Gnolls return".
std::string devourText(const battle::Unit & gnolls, const battle::Unit & corpse);
}
