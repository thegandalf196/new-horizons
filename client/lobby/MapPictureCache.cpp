/*
 * MapPictureCache.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "MapPictureCache.h"

#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/filesystem/ResourcePath.h"

const MapPictureCache::Levels * MapPictureCache::find(const File & file) const
{
	const auto entry = known.find(file.path);
	return entry != known.end() && entry->second.file == file ? &entry->second.levels : nullptr;
}

const MapPictureCache::Levels & MapPictureCache::store(const File & file, Levels levels)
{
	if(known.size() >= MOST_MAPS && !known.contains(file.path))
		known.clear();
	return known.insert_or_assign(file.path, Entry{file, std::move(levels)}).first->second.levels;
}

MapPictureCache::File MapPictureCache::fileOf(const ResourcePath & map)
{
	const auto path = CResourceHandler::get()->getResourceName(map);
	if(!path)
		return {map.getName()}; // inside an archive
	boost::system::error_code problem;
	File file{path->string()};
	file.size = boost::filesystem::file_size(*path, problem);
	file.written = boost::filesystem::last_write_time(*path, problem);
	return file;
}
