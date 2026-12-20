/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../battle/BattleTacticalIndicators.h"
#include <cstdlib>
#include <iostream>

namespace
{
void require(bool value, const char * message)
{
	if(!value)
	{
		std::cerr << message << '\n';
		std::exit(EXIT_FAILURE);
	}
}
}

int main()
{
	using namespace battleTacticalIndicators;
	for(int row : {2, 3})
	{
		const BattleHex center(7, row);
		const BattleHex right = center.cloneInDirection(BattleHex::RIGHT);
		const BattleHexArray singleton{center};
		for(size_t edge = 0; edge < 6; ++edge)
			require(boundaryEdge(singleton, center, edge), "A single cell has all six outline edges");
		const BattleHexArray pair{center, right};
		require(!boundaryEdge(pair, center, 1) && !boundaryEdge(pair, right, 4),
			"A shared edge disappears from both cells on either row parity");
		require(boundaryEdge(singleton, center, 1), "Different range bands retain their shared boundary");
		const BattleHexArray empty;
		require(!boundaryEdge(empty, center, 0), "Empty regions draw no outlines");
		require(!boundaryEdge(singleton, center, 6), "Out-of-range edge is ignored");
	}
	const BattleHex border(1, 0);
	require(boundaryEdge(BattleHexArray{border}, border, 5), "Battlefield edges retain their outline");
	for(unsigned state = 0; state < 16; ++state)
		require(showOrdinaryIndicators(state & 1, state & 2, state & 4, state & 8) == (state == 0),
			"Tactics and all spell or Order targeting suppress ordinary tactical contours");

	using Preview = battle::RangedShotPreview;
	int evaluated = 0;
	const auto preview = [&evaluated](Preview result)
	{
		return [&evaluated, result]() { ++evaluated; return result; };
	};
	require(firingMark(true, false, false, true, preview(Preview::FULL)) == FiringMark::FULL, "A full shot is green");
	require(firingMark(true, false, true, true, preview(Preview::REDUCED)) == FiringMark::HALF, "A reduced shot is yellow");
	require(firingMark(true, false, false, true, preview(Preview::IMPOSSIBLE)) == FiringMark::BLOCKED,
		"An impossible shot is grey");
	require(firingMark(true, false, true, false, preview(Preview::IMPOSSIBLE)) == FiringMark::BLOCKED,
		"A hostile unit beyond Range is marked grey");
	evaluated = 0;
	require(firingMark(true, false, false, false, preview(Preview::FULL)) == FiringMark::NONE,
		"An empty hex beyond Range carries no mark");
	require(firingMark(false, false, false, true, preview(Preview::FULL)) == FiringMark::NONE,
		"An obstacle carries no mark");
	require(firingMark(true, true, true, true, preview(Preview::FULL)) == FiringMark::NONE,
		"The shooter's allies carry no mark");
	require(evaluated == 0, "Unmarked hexes are never evaluated");
	return EXIT_SUCCESS;
}
