/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <map>
#include <memory>

class CCallback;
class CGHeroInstance;
struct CPathsInfo;

namespace horizons
{
/// The pathfinder's result for each hero. It is the dearest single step of a decision, and between two
/// commands several plans ask for the same hero: its own work and a meeting with another army.
class RouteBook
{
	std::map<ObjectInstanceID,std::shared_ptr<const CPathsInfo>> pages;
public:
	const CPathsInfo & of(CCallback & cb, const CGHeroInstance & hero);
	/// After every command: it may have moved a hero or removed an object.
	void clear() { pages.clear(); }
};
}
