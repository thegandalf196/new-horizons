/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <string>
#include <vector>
class CBattleInfoCallback;
namespace battle { class Unit; }
/// Creature-window rows of the faction Tents: a deployed Tent's current action
/// value, and the Shaman's Yurt tonic a recipient holds.
namespace tentStatusPresentation
{
struct Row
{
	std::string text;
	std::string image;
	std::string help;
};
std::vector<Row> rows(const CBattleInfoCallback & battle, const battle::Unit & unit);
}
