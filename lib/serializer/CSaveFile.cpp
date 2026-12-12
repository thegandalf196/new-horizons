/*
 * CSaveFile.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CSaveFile.h"
#include "../ScopeGuard.h"

#include <cerrno>
#include <cstdio>
#include <system_error>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

CSaveFile::CSaveFile()
	: serializer(this)
{
	saveData.reserve(128*1024);
	static constexpr const char * SAVE_HEADER = "VCMI";

	write(reinterpret_cast<const std::byte*>(SAVE_HEADER), 4); //write magic identifier
	serializer & ESerializationVersion::CURRENT; //write format version
	write(reinterpret_cast<const std::byte*>(SAVEGAME_MAGIC.c_str()), SAVEGAME_MAGIC.length());
}

void CSaveFile::write(const boost::filesystem::path & fileName)
{
	const auto status = boost::filesystem::symlink_status(fileName);
	if(boost::filesystem::exists(status) && !boost::filesystem::is_regular_file(status))
		throw std::runtime_error("Save destination is not a regular file");

	// Exclusive creation and replacement in the destination directory keep readers on
	// the previous complete save until the new bytes have been written and flushed.
	const auto temporary = fileName.parent_path() / boost::filesystem::unique_path(".vcmi-save-%%%%%%%%-%%%%%%%%.tmp");
#ifdef _WIN32
	if(boost::filesystem::exists(status))
	{
		const DWORD attributes = GetFileAttributesW(fileName.c_str());
		if(attributes == INVALID_FILE_ATTRIBUTES)
			throw std::system_error(GetLastError(), std::system_category(), "Inspect existing save");
		if(attributes & FILE_ATTRIBUTE_READONLY)
			throw std::system_error(ERROR_ACCESS_DENIED, std::system_category(), "Read-only save");
	}
	std::FILE * stream = _wfopen(temporary.c_str(), L"wbx");
#else
	// Never expose the temporary inode more broadly than the existing save,
	// even while the process is still opening the stdio stream.
	const bool replacing = boost::filesystem::exists(status);
	if(replacing)
	{
		// A directory rename alone does not respect a write-protected slot.
		// Ask the OS for write access without truncating the previous save.
		const int existing = ::open(fileName.c_str(), O_WRONLY | O_NOFOLLOW | O_NONBLOCK);
		if(existing < 0)
			throw std::system_error(errno, std::generic_category(), "Open existing save");
		if(::close(existing) != 0)
			throw std::system_error(errno, std::generic_category(), "Close existing save");
	}
	const mode_t permissions = replacing ? (static_cast<mode_t>(status.permissions()) & 0777) : 0666;
	const int temporaryFd = ::open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY, permissions);
	if(temporaryFd < 0)
		throw std::system_error(errno, std::generic_category(), "Create temporary save");
	std::FILE * stream = ::fdopen(temporaryFd, "wb");
	if(!stream)
	{
		const int error = errno;
		::close(temporaryFd);
		::unlink(temporary.c_str());
		throw std::system_error(error, std::generic_category(), "Open temporary save");
	}
#endif
	if(!stream)
		throw std::system_error(errno, std::generic_category(), "Create temporary save");
	bool published = false;
	const auto cleanup = vstd::makeScopeGuard([&]()
	{
		if(stream)
			std::fclose(stream);
		if(!published)
		{
			boost::system::error_code ignored;
			boost::filesystem::remove(temporary, ignored);
		}
	});

#ifndef _WIN32
	// Reapply the old mode through the open descriptor because creation applies umask.
	if(replacing && ::fchmod(temporaryFd, permissions) != 0)
		throw std::system_error(errno, std::generic_category(), "Preserve save permissions");
#endif
	if(std::fwrite(saveData.data(), 1, saveData.size(), stream) != saveData.size() || std::fflush(stream) != 0)
		throw std::system_error(errno, std::generic_category(), "Write temporary save");
#ifdef _WIN32
	if(_commit(_fileno(stream)) != 0)
#else
	if(::fsync(fileno(stream)) != 0)
#endif
		throw std::system_error(errno, std::generic_category(), "Flush temporary save");
	if(std::fclose(std::exchange(stream, nullptr)) != 0)
		throw std::system_error(errno, std::generic_category(), "Close temporary save");

#ifdef _WIN32
	// Retain the existing slot's security descriptor on NTFS. Never fall
	// back to replacing a locked or protected file by deleting it first.
	if(boost::filesystem::exists(status))
	{
		// A freshly published file can briefly be held by an indexer. Retry
		// only failures that leave both old and replacement paths intact.
		for(unsigned attempt = 0; ; ++attempt)
		{
			if(ReplaceFileW(fileName.c_str(), temporary.c_str(), nullptr, 0, nullptr, nullptr))
				break;
			const auto error = GetLastError();
			if(attempt >= 3 || (error != ERROR_UNABLE_TO_REMOVE_REPLACED && error != ERROR_SHARING_VIOLATION))
				throw std::system_error(error, std::system_category(), "Replace save");
			Sleep(10u << attempt);
		}
	}
	else if(!MoveFileExW(temporary.c_str(), fileName.c_str(), MOVEFILE_WRITE_THROUGH))
		throw std::system_error(GetLastError(), std::system_category(), "Publish save");
#else
	boost::filesystem::rename(temporary, fileName);
#endif
	published = true;
#ifndef _WIN32
	// The rename committed. A mount that cannot sync directory entries can
	// still serve the completed file, though durability across power loss varies.
	const auto directory = fileName.has_parent_path() ? fileName.parent_path() : boost::filesystem::path(".");
	const int fd = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY);
	if(fd < 0 || ::fsync(fd) != 0)
		logGlobal->warn("Could not sync save directory after replacement: %s", directory.string());
	if(fd >= 0)
		::close(fd);
#endif
}

int CSaveFile::write(const std::byte * data, unsigned size)
{
	saveData.insert(saveData.end(), data, data + size);
	return size;
}
