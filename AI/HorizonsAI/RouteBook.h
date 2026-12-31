/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/int3.h"
#include <limits>
#include <map>
#include <memory>
#include <vector>

class CCallback;
class CGHeroInstance;
class CPathfinder;
struct CPathsInfo;

namespace horizons
{
/// The pathfinder's result for each hero. It is the dearest single step of a decision, and between two
/// commands several plans ask for the same hero: its own work and a meeting with another army.
class RouteBook
{
	/// A search is stopped once its reader knows enough, and goes on from there for the next one.
	struct Page
	{
		std::shared_ptr<CPathsInfo> paths;
		int movement = 0; ///< the hero had left; its position and what else its steps depend on are in `paths` and `heroes`
		float settled = 0; ///< Everything nearer than this many days is final; the largest float when all is.
		std::unique_ptr<CPathfinder> search; ///< In progress. Writes to `paths` and reads the game as it was at its start.
		Page();
		~Page();
	};
	std::map<ObjectInstanceID,Page> pages;
	std::vector<std::pair<ObjectInstanceID,int3>> heroes; ///< of the player on the map, when the first page was written
	uint64_t memory = 0; ///< What the player's team remembered of the map when the first page was written, by number.
	std::vector<std::shared_ptr<CPathsInfo>> blank; ///< Used pages: a map's worth of nodes is slow to allocate.
	Page & open(CCallback & cb, const CGHeroInstance & hero);
	void retire(Page & page);
	/// Searches on until the way to the tile is final or known to take `limit` days at least.
	const Page & settle(CCallback & cb, const CGHeroInstance & hero, const int3 & tile, double limit);
public:
	RouteBook() = default;
	/// A search in progress cannot be copied. Said here because the Windows compiler writes out the copy of
	/// every exported class that holds a book, and would try to copy the pages.
	RouteBook(const RouteBook &) = delete;
	RouteBook & operator=(const RouteBook &) = delete;
	RouteBook(RouteBook &&) = default;
	RouteBook & operator=(RouteBook &&) = default;
	static constexpr double unreachable = std::numeric_limits<double>::max();
	/// To everywhere the hero gets in the days ahead.
	const CPathsInfo & of(CCallback & cb, const CGHeroInstance & hero);
	/// The same, but only the way to this tile is certain to be there.
	const CPathsInfo & toward(CCallback & cb, const CGHeroInstance & hero, const int3 & tile);
	/// Days to the tile; `limit` or more when it is no nearer than that.
	double days(CCallback & cb, const CGHeroInstance & hero, const int3 & tile, double limit = unreachable);
	/// After every command: it may have moved a hero or removed an object.
	void clear();
	/// After a command that moved nobody and changed nothing on the map, such as a building or a recruitment:
	/// keeps the pages of the heroes it left as they were. A hero that appeared or stepped aside clears the book,
	/// and so does anything new the team learned of the map.
	void recheck(CCallback & cb);
};
}
