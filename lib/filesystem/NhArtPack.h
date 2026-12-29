/*
 * NhArtPack.h, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include "NhArtSha256.h"

namespace nhart
{
inline constexpr std::string_view MANIFEST_NAME = ".nhart/manifest.json";

struct DLL_LINKAGE Record
{
	std::string name;
	ui64 offset;
	ui64 size;
	Digest digest;
};

/// The whole artwork package in memory. The constructor checks its structure and the SHA-256 of
/// every payload, and nothing changes the bytes afterwards: any thread may read them, and a file
/// that is replaced, edited or truncated while the game runs cannot change what the game shows.
class DLL_LINKAGE VerifiedPack : boost::noncopyable
{
	std::vector<ui8> bytes;
	std::vector<Record> records;
	std::time_t lastWriteTime;
public:
	/// Throws DataLoadingException when the file is not a complete, undamaged package, and the
	/// exceptions of the file system and of memory allocation. Use openVerifiedPack.
	explicit VerifiedPack(const boost::filesystem::path & source);

	const std::vector<Record> & getRecords() const { return records; }
	size_t fileSize() const { return bytes.size(); }
	/// Of the file, before it was read.
	std::time_t getLastWriteTime() const { return lastWriteTime; }
	/// The view stays valid for the lifetime of the pack.
	std::span<const ui8> payload(const Record & record) const;
};

/// Reads and verifies the package once; later mounts of the same file share that copy while it is in use.
/// Every failure, including a file that disappeared or too little memory, is a DataLoadingException for the player.
DLL_LINKAGE std::shared_ptr<const VerifiedPack> openVerifiedPack(const boost::filesystem::path & archive);
}
