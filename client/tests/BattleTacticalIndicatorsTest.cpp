/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../battle/BattleTacticalIndicators.h"
#include <cstdlib>
#include <array>
#include <utility>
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

	for(unsigned state = 0; state < 8; ++state)
	{
		const bool ordinary = state & 1;
		const bool firingOption = state & 2;
		const bool opportunityOption = state & 4;
		const auto visible = overlayVisibility(ordinary, firingOption, opportunityOption);
		require(visible.firing == (ordinary && firingOption), "The firing option hides only the firing overlay");
		require(visible.opportunity == (ordinary && opportunityOption),
			"The attack of opportunity option hides only the dashed outlines");
	}

	// The cell geometry follows the stock grid line: tips, slanted edges and sides.
	const std::array<std::pair<int, int>, 10> gridLine{{{19, 0}, {25, 0}, {22, 0}, {17, 1}, {1, 9}, {0, 10},
		{0, 25}, {44, 25}, {22, 51}, {44, 41}}};
	for(const auto & [x, y] : gridLine)
		require(cellEdgeDistance(x, y) == 0, "The grid line lies at distance zero");
	require(cellEdgeDistance(0, 0) < 0 && cellEdgeDistance(44, 51) < 0, "Cell corners lie outside the hex");
	require(cellEdgeDistance(22, 25) > 10 && cellEdgeDistance(2, 25) == 2, "Distance grows inward");

	const auto same = [](const ColorRGBA & a, const ColorRGBA & b)
	{
		return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
	};
	for(int y = 0; y < FIRING_CELL_HEIGHT; ++y)
		for(int x = 0; x < FIRING_CELL_WIDTH; ++x)
		{
			require(firingCellPixel(FiringMark::NONE, x, y).a == 0, "An unmarked hex draws nothing");
			if(cellEdgeDistance(x, y) <= 1)
				for(const auto mark : {FiringMark::FULL, FiringMark::HALF, FiringMark::BLOCKED})
					require(firingCellPixel(mark, x, y).a == 0, "The grid line and the area outside stay clear");
		}
	const auto borderPixel = [](FiringMark mark) { return firingCellPixel(mark, 2, 25); };
	require(same(borderPixel(FiringMark::FULL), firingCellPixel(FiringMark::FULL, 22, 2))
		&& same(borderPixel(FiringMark::FULL), firingCellPixel(FiringMark::FULL, 42, 40)),
		"Each category draws one border colour all around");
	require(!same(borderPixel(FiringMark::FULL), borderPixel(FiringMark::HALF))
		&& !same(borderPixel(FiringMark::HALF), borderPixel(FiringMark::BLOCKED))
		&& !same(borderPixel(FiringMark::FULL), borderPixel(FiringMark::BLOCKED)), "The three categories differ");
	for(const auto mark : {FiringMark::FULL, FiringMark::HALF, FiringMark::BLOCKED})
		require(borderPixel(mark).a >= 180 && firingCellPixel(mark, 22, 25).a <= 24,
			"The border carries the colour and the fill stays faint");
	return EXIT_SUCCESS;
}
