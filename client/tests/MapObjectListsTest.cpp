/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../mapView/MapObjectLists.h"
#include <iostream>

namespace
{
void require(bool condition, const char * message)
{
	if(!condition)
		throw std::runtime_error(message);
}
}

int main()
{
	try
	{
		MapObjectLists<std::vector<int>> lists(int3(10, 20, 2));
		const auto & read = lists;
		const int3 topRow(3, 0, 1);
		const int3 above(3, -1, 1);
		const int3 farAbove(3, -2, 1);

		require(lists.isInMap(topRow) && !lists.isInMap(above), "The row above the map is not part of the map");
		require(!lists.isInMap(int3(10, 0, 0)) && !lists.isInMap(int3(0, 20, 0)) && !lists.isInMap(int3(0, 0, 2)), "Tiles past the far edges are not part of the map");
		require(read[above].empty() && read[int3(-5, 40, 7)].empty(), "Nothing reaches over the edge at first");

		lists.edit(topRow).push_back(7);
		lists.edit(above).push_back(7);
		lists.edit(above).push_back(8);
		require(read[topRow] == std::vector<int>{7}, "A tile of the map must keep its object");
		require(read[above] == std::vector<int>({7, 8}), "Objects that reach over the edge must be kept in order");
		require(read[farAbove].empty() && read[int3(3, -1, 0)].empty(), "Other tiles and levels beyond the edge stay empty");

		lists.remove(above, 7);
		require(read[above] == std::vector<int>{8} && read[topRow] == std::vector<int>{7}, "Only the asked tile must lose its object");
		lists.remove(above, 8);
		lists.remove(above, 8);
		lists.remove(topRow, 7);
		require(read[above].empty() && read[topRow].empty(), "Removed objects must be gone, also when removed twice");

		require(lists.nearestInMap(farAbove) == topRow, "A tile above the map belongs to the top row");
		require(lists.nearestInMap(int3(-3, 25, 0)) == int3(0, 19, 0), "A tile past a corner belongs to that corner");
		require(lists.nearestInMap(int3(4, 5, 1)) == int3(4, 5, 1), "A tile of the map belongs to itself");
	}
	catch(const std::exception & error)
	{
		std::cerr << error.what() << '\n';
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}
