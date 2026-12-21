/*
 * BugReportData.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "../StdInc.h"
#include "BugReportData.h"
#include "BugReportLogSelection.h"
#include <boost/filesystem.hpp>
#include <boost/filesystem/fstream.hpp>
#include <boost/interprocess/sync/file_lock.hpp>
#include <algorithm>
#include <cctype>

namespace bugReport
{
static std::string readTail(const boost::filesystem::path & file, std::size_t maxBytes)
{
	if(boost::filesystem::is_symlink(file) || !boost::filesystem::is_regular_file(file))
		throw std::runtime_error("Report log is unavailable");
	boost::filesystem::ifstream input(file, std::ios::binary);
	input.seekg(0, std::ios::end);
	const std::streamoff size = input.tellg();
	if(size < 0)
		throw std::runtime_error("Report log could not be read");
	const auto offset = size > static_cast<std::streamoff>(maxBytes) ? size - static_cast<std::streamoff>(maxBytes) : std::streamoff(0);
	input.seekg(offset);
	std::string text(static_cast<std::size_t>(size - offset), '\0');
	input.read(text.data(), static_cast<std::streamsize>(text.size()));
	text.resize(static_cast<std::size_t>(input.gcount()));
	if(offset != 0)
	{
		// The first line is cut somewhere in its middle.
		const auto newline = text.find('\n');
		text = newline == std::string::npos ? std::string() : text.substr(newline + 1);
	}
	return text;
}

std::string readSessionLog(const boost::filesystem::path & file)
{
	constexpr std::size_t maxBytes = 4 * 1024 * 1024;
	auto text = readTail(file, maxBytes);
	const auto previous = file.parent_path() / "client.previous.log";
	if(file.filename() == "client.log" && boost::filesystem::is_regular_file(previous))
		text = readTail(previous, maxBytes) + text;
	return text;
}

std::string readSanitizedLog(const boost::filesystem::path & file, const PrivateTerms & terms)
{
	return selectLog(readSessionLog(file), terms).text;
}

std::string readSanitizedLog(const boost::filesystem::path & file)
{
	return readSanitizedLog(file, environmentPrivateTerms());
}

Attachments findAttachments(const boost::filesystem::path & logsDirectory, const boost::filesystem::path & savesDirectory,
	const SessionFacts & facts, std::int64_t notBeforeSeconds)
{
	Attachments result;
	boost::system::error_code error;
	std::time_t newest = 0;
	if(boost::filesystem::is_directory(logsDirectory, error))
	{
		for(boost::filesystem::directory_iterator it(logsDirectory, error), end; !error && it != end; it.increment(error))
		{
			const auto name = it->path().filename().string();
			const std::string suffix = "_crashinfo.dmp";
			if(name.size() <= suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
				continue;
			boost::system::error_code fileError;
			if(!boost::filesystem::is_regular_file(it->path(), fileError) || boost::filesystem::file_size(it->path(), fileError) == 0)
				continue;
			const auto written = boost::filesystem::last_write_time(it->path(), fileError);
			if(fileError || static_cast<std::int64_t>(written) < notBeforeSeconds || written < newest)
				continue;
			newest = written;
			result.crashDump = it->path();
		}
	}
	// The game names a save "Saves/<game>/<name>"; anything else is not a path to follow.
	const std::string root = "saves/";
	bool namedByGame = facts.loadedSave.size() > root.size() && facts.loadedSave.find("..") == std::string::npos
		&& facts.loadedSave.find_first_of("<>:\\") == std::string::npos;
	for(std::size_t i = 0; namedByGame && i < root.size(); ++i)
		namedByGame = std::tolower(static_cast<unsigned char>(facts.loadedSave[i])) == root[i];
	if(namedByGame)
	{
		const auto save = savesDirectory / (facts.loadedSave.substr(root.size()) + ".vsgm1");
		if(boost::filesystem::is_regular_file(save, error))
			result.save = save;
		else if(boost::filesystem::is_directory(save.parent_path(), error))
			result.save = save.parent_path();
	}
	return result;
}

std::string attachmentText(const Attachments & attachments, const std::string & homeDirectory)
{
	const auto shown = [&homeDirectory](const boost::filesystem::path & path)
	{
		const auto text = path.string();
		const bool underHome = homeDirectory.size() > 3 && text.size() > homeDirectory.size()
			&& text.compare(0, homeDirectory.size(), homeDirectory) == 0
			&& (text[homeDirectory.size()] == '/' || text[homeDirectory.size()] == '\\');
		if(!underHome)
			return text;
		return (homeDirectory.find('\\') != std::string::npos ? "%USERPROFILE%" : "~") + text.substr(homeDirectory.size());
	};
	std::string result;
	if(!attachments.crashDump.empty())
		result += "A crash dump was saved:\n" + shown(attachments.crashDump) + "\n\n";
	if(!attachments.save.empty())
		result += "The save this game was loaded from:\n" + shown(attachments.save) + "\n\n";
	if(result.empty())
		return result;
	result += "This helps find the cause. Nothing is uploaded from here.";
	if(!attachments.crashDump.empty())
		result += " On GitHub, drag the crash dump into the issue text.";
	if(!attachments.save.empty())
		result += " Put the save into a ZIP and drag that into the issue text; GitHub accepts a save only that way.";
	return result;
}

bool dismissSession(const boost::filesystem::path & directory)
{
	const auto pending = directory / "pending";
	const auto lockPath = directory / "active.lock";
	if(boost::filesystem::is_symlink(directory) || boost::filesystem::is_symlink(lockPath)
		|| !boost::filesystem::is_regular_file(pending) || !boost::filesystem::is_regular_file(lockPath))
		return false;
	boost::interprocess::file_lock lock(lockPath.string().c_str());
	if(!lock.try_lock())
		return false;
	try
	{
		boost::filesystem::rename(pending, directory / "dismissed");
		lock.unlock();
		return true;
	}
	catch(...)
	{
		lock.unlock();
		throw;
	}
}

bool saveReviewedLog(const boost::filesystem::path & file, const std::string & text)
{
	// Caller owns destination selection; C++ fstreams lack portable exclusive
	// creation. Reserve a NEW directory atomically, then write a fixed filename.
	if(!boost::filesystem::create_directory(file))
		return false;
	boost::filesystem::permissions(file, boost::filesystem::owner_all);
	boost::filesystem::ofstream output(file / "reviewed-report.txt", std::ios::binary);
	output << text;
	output.close();
	return static_cast<bool>(output);
}
}
