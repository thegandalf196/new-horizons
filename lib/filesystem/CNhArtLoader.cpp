/*
 * CNhArtLoader.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "CNhArtLoader.h"

#include "CInputStream.h"
#include "NhArtPack.h"
#include "../ExceptionsCommon.h"
#include "../texts/TextOperations.h"

namespace
{
/// One payload of a pack that stays in memory for as long as the stream does.
class NhArtInputStream final : public CInputStream
{
	std::shared_ptr<const nhart::VerifiedPack> pack;
	std::span<const ui8> data;
	si64 position = 0;

	si64 length() const { return static_cast<si64>(data.size()); }
public:
	NhArtInputStream(std::shared_ptr<const nhart::VerifiedPack> owner, const nhart::Record & record)
		: pack(std::move(owner)), data(pack->payload(record))
	{
	}
	si64 read(ui8 * target, si64 size) override
	{
		if(size < 0)
			return -1;
		const auto count = std::min(size, length() - position);
		std::copy_n(data.begin() + position, count, target);
		position += count;
		return count;
	}
	si64 seek(si64 target) override
	{
		if(target < 0)
			return -1;
		position = std::min(target, length());
		return position;
	}
	si64 skip(si64 delta) override
	{
		if(delta < -position)
			return -1;
		const auto previous = position;
		seek(delta > length() - position ? length() : position + delta);
		return position - previous;
	}
	si64 tell() override { return position; }
	si64 getSize() override { return length(); }
};
}

CNhArtLoader::CNhArtLoader(std::string mountPoint, boost::filesystem::path archive)
	: archive(std::move(archive)), mountPoint(std::move(mountPoint)), pack(nhart::openVerifiedPack(this->archive)),
	lastWriteTime(boost::filesystem::last_write_time(this->archive))
{
	const ResourcePath manifest(this->mountPoint + std::string(nhart::MANIFEST_NAME));
	const auto & records = pack->getRecords();
	for(size_t i = 0; i < records.size(); ++i)
	{
		ResourcePath resource(this->mountPoint + records[i].name);
		// Packaging metadata is not a gameplay resource, and nothing else may take its name.
		if(records[i].name == nhart::MANIFEST_NAME)
			continue;
		if(resource == manifest || !entries.emplace(resource, i).second)
			throw DataLoadingException("Two entries of the artwork package '" + this->archive.filename().string()
				+ "' have the same game resource name: " + records[i].name);
	}
}

std::unique_ptr<CInputStream> CNhArtLoader::load(const ResourcePath & resourceName) const
{
	const auto & record = pack->getRecords()[entries.at(resourceName)];
	logGlobal->trace("Loading NHART resource %s from %s", record.name, archive.filename().generic_string());
	return std::make_unique<NhArtInputStream>(pack, record);
}

bool CNhArtLoader::existsResource(const ResourcePath & resourceName) const
{
	return entries.count(resourceName) != 0;
}

std::string CNhArtLoader::getMountPoint() const
{
	return mountPoint;
}

std::unordered_set<ResourcePath> CNhArtLoader::getFilteredFiles(std::function<bool(const ResourcePath &)> filter) const
{
	std::unordered_set<ResourcePath> result;
	for(const auto & [resource, record] : entries)
		if(filter(resource))
			result.insert(resource);
	return result;
}

std::string CNhArtLoader::getFullFileURI(const ResourcePath & resourceName) const
{
	return TextOperations::filesystemPathToUtf8(archive) + '/' + pack->getRecords()[entries.at(resourceName)].name;
}

std::time_t CNhArtLoader::getLastWriteTime(const ResourcePath & resourceName) const
{
	entries.at(resourceName);
	return lastWriteTime;
}
