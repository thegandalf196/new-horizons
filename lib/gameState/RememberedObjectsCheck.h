/*
 * RememberedObjectsCheck.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "RememberedObjects.h"

/// Developer check of RememberedObjects. It remembers a picture of every object a team knows and looks
/// at the whole map after every pack, so it needs no list of the packs that change a picture.
/// Too slow for play.
class RememberedObjectsCheck
{
public:
	explicit RememberedObjectsCheck(const CGameState & gs);

	void follow(const CGameState & gs, const RememberedObjects & records);
	/// Log every object that the records remember differently and return their number.
	size_t compare(const CGameState & gs, const RememberedObjects & records) const;

private:
	using Pictures = std::map<ObjectInstanceID, ObjectPicture>;

	static Pictures livePictures(const CGameState & gs);

	std::map<TeamID, Pictures> known;
	std::map<TeamID, std::set<ObjectInstanceID>> seen; ///< watched after the last pack, so just before the next one
};
