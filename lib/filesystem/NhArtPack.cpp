/*
 * NhArtPack.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "NhArtPack.h"

#include "CFileInputStream.h"
#include "../ExceptionsCommon.h"
#include "../json/JsonParser.h"

#include <array>
#include <limits>
#include <mutex>

namespace
{
constexpr ui64 MAX_PACK_SIZE = 1024 * 1024 * 1024;
constexpr ui64 HEADER_SIZE = 32;
constexpr ui64 RECORD_SIZE = 56;
constexpr ui64 MAX_ENTRIES = 1000000;
constexpr ui64 MAX_INDEX_SIZE = 256 * 1024 * 1024;
constexpr ui32 MAX_NAME_SIZE = 4096;

void requireIntactPack(bool condition, const std::string & reason, const std::string & archiveName)
{
	if(!condition)
		throw DataLoadingException("The artwork package '" + archiveName + "' is damaged or incomplete (" + reason
			+ "). Please extract the complete New Horizons package again.");
}

/// Reads the little-endian fields of a pack that is already in memory.
class Cursor
{
	std::span<const ui8> bytes;
	const std::string & archiveName;
	size_t position;
public:
	Cursor(std::span<const ui8> bytes, const std::string & archiveName, size_t position = 0)
		: bytes(bytes), archiveName(archiveName), position(position)
	{
	}

	size_t remaining() const { return bytes.size() - position; }

	std::span<const ui8> take(size_t count, const std::string & field)
	{
		requireIntactPack(count <= remaining(), "truncated " + field, archiveName);
		const auto result = bytes.subspan(position, count);
		position += count;
		return result;
	}

	ui64 number(size_t width)
	{
		ui64 result = 0;
		const auto field = take(width, "integer field");
		for(size_t i = 0; i < width; ++i)
			result |= static_cast<ui64>(field[i]) << (i * 8);
		return result;
	}
};

bool validUtf8(const std::string & name)
{
	for(size_t i = 0; i < name.size();)
	{
		const auto first = static_cast<ui8>(name[i++]);
		if(first < 0x80)
			continue;
		unsigned int following;
		ui32 code;
		ui32 minimum;
		if(first >= 0xc2 && first <= 0xdf)
		{
			following = 1;
			code = first & 0x1f;
			minimum = 0x80;
		}
		else if(first >= 0xe0 && first <= 0xef)
		{
			following = 2;
			code = first & 0x0f;
			minimum = 0x800;
		}
		else if(first >= 0xf0 && first <= 0xf4)
		{
			following = 3;
			code = first & 0x07;
			minimum = 0x10000;
		}
		else
			return false;
		if(following > name.size() - i)
			return false;
		while(following--)
		{
			const auto next = static_cast<ui8>(name[i++]);
			if((next & 0xc0) != 0x80)
				return false;
			code = (code << 6) | (next & 0x3f);
		}
		if(code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
			return false;
	}
	return true;
}

bool validName(const std::string & name)
{
	if(name == ".nhart/manifest.json")
		return true;
	if(name.empty() || name.front() == '/' || name.find_first_of("\\:") != std::string::npos
		|| name.find('\0') != std::string::npos || !validUtf8(name))
		return false;
	for(size_t start = 0; start <= name.size();)
	{
		const auto end = name.find('/', start);
		const auto part = name.substr(start, end == std::string::npos ? end : end - start);
		if(part.empty() || part == "." || part == ".." || part.back()=='.' || part.back()==' '
			|| std::any_of(part.begin(),part.end(),[](unsigned char c){return c<32 || c==127;}))
			return false;
		auto stem=part.substr(0,part.find('.'));
		std::transform(stem.begin(),stem.end(),stem.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
		if(stem=="CON" || stem=="PRN" || stem=="AUX" || stem=="NUL"
			|| (stem.size()==4 && (stem.substr(0,3)=="COM" || stem.substr(0,3)=="LPT") && stem[3]>='1' && stem[3]<='9'))
			return false;
		if(end == std::string::npos)
			break;
		start = end + 1;
	}
	return true;
}

std::vector<ui8> readWholePack(const boost::filesystem::path & source, const std::string & archiveName)
{
	requireIntactPack(boost::filesystem::is_regular_file(source), "not an ordinary file", archiveName);
#ifndef _WIN32
	requireIntactPack(boost::filesystem::hard_link_count(source) == 1, "the file is hard-linked elsewhere", archiveName);
#endif
	const auto size = boost::filesystem::file_size(source);
	requireIntactPack(size >= HEADER_SIZE, "missing header", archiveName);
	requireIntactPack(size <= MAX_PACK_SIZE, "larger than 1 GiB", archiveName);
	std::vector<ui8> bytes(static_cast<size_t>(size));
	CFileInputStream stream(source);
	requireIntactPack(stream.getSize() == static_cast<si64>(size) && stream.read(bytes.data(), stream.getSize()) == static_cast<si64>(size),
		"the file could not be read completely", archiveName);
	return bytes;
}

std::vector<nhart::Record> readIndex(std::span<const ui8> bytes, const std::string & archiveName)
{
	const auto check = [&archiveName](bool condition, const std::string & reason)
	{
		requireIntactPack(condition, reason, archiveName);
	};
	constexpr std::array<ui8, 8> expectedMagic{'N', 'H', 'A', 'R', 'T', '\r', '\n', 0x1a};
	Cursor header(bytes, archiveName);
	const auto magic = header.take(expectedMagic.size(), "header magic");
	check(std::equal(magic.begin(), magic.end(), expectedMagic.begin()), "incorrect magic");
	check(header.number(4) == 1, "unsupported version");
	check(header.number(4) == 0, "unsupported header flags");
	const auto indexOffset = header.number(8);
	const auto count = header.number(8);
	check(indexOffset >= HEADER_SIZE && indexOffset <= bytes.size(), "index offset outside archive bounds");
	const auto indexSize = bytes.size() - indexOffset;
	check(count <= MAX_ENTRIES, "entry count exceeds limit");
	check(indexSize <= MAX_INDEX_SIZE, "index size exceeds limit");
	check(count <= indexSize / RECORD_SIZE, "entry count cannot fit in index");

	Cursor index(bytes, archiveName, static_cast<size_t>(indexOffset));
	std::vector<std::pair<ui64, ui64>> ranges;
	std::vector<nhart::Record> records;
	ranges.reserve(count);
	records.reserve(count);
	for(ui64 i = 0; i < count; ++i)
	{
		const auto nameSize = index.number(4);
		check(nameSize >= 1 && nameSize <= MAX_NAME_SIZE, "name length outside 1..4096");
		check(index.number(4) == 0, "nonzero record reserved field");
		const auto offset = index.number(8);
		const auto length = index.number(8);
		nhart::Digest digest{};
		const auto storedDigest = index.take(digest.size(), "digest field");
		std::copy(storedDigest.begin(), storedDigest.end(), digest.begin());
		const auto storedName = index.take(static_cast<size_t>(nameSize), "resource name");
		std::string name(storedName.begin(), storedName.end());
		check(validName(name), "invalid UTF-8 or unsafe relative resource name");
		check(offset >= HEADER_SIZE && offset <= indexOffset && length <= indexOffset - offset,
			"payload offset/length outside payload bounds");
		records.push_back({std::move(name), offset, length, digest});
		if(length > 0)
			ranges.emplace_back(offset, offset + length);
	}
	check(index.remaining() == 0, "index does not end exactly at EOF");
	std::sort(ranges.begin(), ranges.end());
	for(size_t i = 1; i < ranges.size(); ++i)
		check(ranges[i - 1].second <= ranges[i].first, "overlapping payload ranges");
	return records;
}

void verifyManifest(std::span<const ui8> bytes, const std::vector<nhart::Record> & records, const std::string & archiveName)
{
	const auto check = [&archiveName](bool condition, const std::string & reason)
	{
		requireIntactPack(condition, reason, archiveName);
	};
	const auto metadata = std::find_if(records.begin(), records.end(), [](const auto & record) { return record.name == nhart::MANIFEST_NAME; });
	check(metadata != records.end() && metadata->size <= MAX_INDEX_SIZE, "missing or oversized embedded manifest");
	JsonParsingSettings parsing;
	parsing.mode = JsonParsingSettings::JsonFormatMode::JSON;
	JsonParser parser(reinterpret_cast<const char *>(bytes.data() + metadata->offset), static_cast<size_t>(metadata->size), parsing);
	const auto manifest = parser.parse("NHART embedded manifest");
	check(parser.isValid() && manifest.isStruct() && manifest["format"].isNumber() && manifest["format"].Float() == 1
		&& manifest["entries"].isVector(), "invalid embedded manifest");
	std::map<std::string, const nhart::Record *> selected;
	for(const auto & record : records)
		if(record.name != nhart::MANIFEST_NAME)
			selected.emplace(record.name, &record);
	check(manifest["entries"].Vector().size() == selected.size(), "manifest inventory count mismatch");
	for(const auto & declared : manifest["entries"].Vector())
	{
		check(declared.isStruct() && declared["resource"].isString() && declared["size"].isNumber() && declared["sha256"].isString(),
			"invalid manifest inventory row");
		const auto found = selected.find(declared["resource"].String());
		check(found != selected.end() && declared["size"].Float() == static_cast<double>(found->second->size)
			&& declared["sha256"].String() == nhart::hex(found->second->digest), "manifest inventory mismatch");
		selected.erase(found);
	}
	check(selected.empty(), "missing manifest inventory row");
}
}

namespace nhart
{
VerifiedPack::VerifiedPack(const boost::filesystem::path & source)
	: lastWriteTime(boost::filesystem::last_write_time(source))
{
	const auto archiveName = source.filename().string();
	bytes = readWholePack(source, archiveName); // lifetime-checked: bytes is the owning member, the vector is moved in
	records = readIndex(bytes, archiveName);
	for(const auto & record : records)
		requireIntactPack(sha256(payload(record)) == record.digest, "checksum mismatch in " + record.name, archiveName);
	verifyManifest(bytes, records, archiveName);
}

std::span<const ui8> VerifiedPack::payload(const Record & record) const
{
	return std::span<const ui8>(bytes).subspan(static_cast<size_t>(record.offset), static_cast<size_t>(record.size));
}

static std::shared_ptr<const VerifiedPack> openShared(const boost::filesystem::path & archive)
{
	static std::mutex mutex;
	static std::map<boost::filesystem::path, std::weak_ptr<const VerifiedPack>> openedPacks;

	// A source tree may link to the pack; the link is resolved once, here.
	const auto source = boost::filesystem::canonical(archive);
	std::lock_guard guard(mutex);
	auto & opened = openedPacks[source];
	if(auto pack = opened.lock())
	{
		requireIntactPack(pack->fileSize() == boost::filesystem::file_size(source) && pack->getLastWriteTime() == boost::filesystem::last_write_time(source),
			"it changed while the game was starting", source.filename().string());
		return pack;
	}
	auto pack = std::make_shared<const VerifiedPack>(source);
	opened = pack;
	logGlobal->info("Verified the NHART artwork package (%zu records)", pack->getRecords().size());
	return pack;
}

std::shared_ptr<const VerifiedPack> openVerifiedPack(const boost::filesystem::path & archive)
{
	const auto failure = [&archive](const std::string & reason, const std::string & remedy)
	{
		return DataLoadingException("The artwork package '" + archive.filename().string() + "' could not be read (" + reason + "). " + remedy);
	};
	try
	{
		return openShared(archive);
	}
	catch(const boost::filesystem::filesystem_error & error)
	{
		throw failure(error.code().message(), "Please extract the complete New Horizons package again.");
	}
	catch(const std::bad_alloc &)
	{
		throw failure("not enough free memory", "Please close other programs and start the game again.");
	}
}
}
