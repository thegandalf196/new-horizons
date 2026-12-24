/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/int3.h"
#include <map>
#include <memory>
#include <vector>

class CCallback;
class CGHeroInstance;
struct CPathsInfo;

namespace horizons
{
/// The pathfinder's result for each hero. It is the dearest single step of a decision, and between two
/// commands several plans ask for the same hero: its own work and a meeting with another army.
class RouteBook
{
	struct Page
	{
		std::shared_ptr<CPathsInfo> paths;
		int movement = 0; ///< the hero had left; its position and what else its steps depend on are in `paths` and `heroes`
	};
	std::map<ObjectInstanceID,Page> pages;
	std::vector<std::pair<ObjectInstanceID,int3>> heroes; ///< of the player on the map, when the first page was written
	std::vector<std::shared_ptr<CPathsInfo>> blank; ///< Used pages: a map's worth of nodes is slow to allocate.
public:
	const CPathsInfo & of(CCallback & cb, const CGHeroInstance & hero);
	/// After every command: it may have moved a hero or removed an object.
	void clear();
	/// After a command that moved nobody and changed nothing on the map, such as a building or a recruitment:
	/// keeps the pages of the heroes it left as they were. A hero that appeared or stepped aside clears the book.
	void recheck(CCallback & cb);
};
}
