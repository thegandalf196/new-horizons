/*
 * RememberedObjectsCheck.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "RememberedObjects.h"

struct CPackForClient;

/// Developer check of RememberedObjects. It remembers a picture of every object a team knows and looks
/// at the whole map after every pack, so it needs no list of the packs that change a picture.
/// Too slow for play.
class RememberedObjectsCheck
{
public:
	/// Begins with what the records say, which a save may have brought.
	RememberedObjectsCheck(const CGameState & gs, const RememberedObjects & records);

	void follow(const CGameState & gs, const RememberedObjects & records);
	/// While players are answered from memory: what others do in their turn to an object out of the team's sight
	/// must not show in what the team is told, even if the picture stays the same.
	void followContents(const CGameState & gs, const CPackForClient & pack);
	/// Log every object that the records remember differently and return their number, with what followContents found.
	size_t compare(const CGameState & gs, const RememberedObjects & records) const;

private:
	using Pictures = std::map<ObjectInstanceID, ObjectPicture>;

	static Pictures livePictures(const CGameState & gs);
	static size_t contentsOf(const CGObjectInstance & object);

	std::map<TeamID, Pictures> known;
	std::map<TeamID, std::set<ObjectInstanceID>> seen; ///< watched after the last pack, so just before the next one
	std::map<TeamID, std::map<ObjectInstanceID, size_t>> contents; ///< at the start of the turn or when last in view
	size_t secretsTold = 0; ///< found by followContents
};
