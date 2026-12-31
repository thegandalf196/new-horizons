/*
 * MapPictureCache.h, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../windows/MapPreview.h"

#include <map>

class ResourcePath;

/// The colours of map pictures already read since the game was started, so that a map file is read
/// once. A file that has changed is read again.
class MapPictureCache
{
public:
	using Levels = std::vector<mapPreview::LevelColors>;
	struct File
	{
		std::string path;
		uintmax_t size = 0;
		std::time_t written = 0;

		bool operator==(const File & other) const = default;
	};

	static constexpr size_t MOST_MAPS = 100; ///< about 100 KB each

	/// Nothing when the file is not known in its present state.
	const Levels * find(const File & file) const;
	const Levels & store(const File & file, Levels levels);

	static File fileOf(const ResourcePath & map);

private:
	struct Entry
	{
		File file;
		Levels levels;
	};
	std::map<std::string, Entry> known;
};
