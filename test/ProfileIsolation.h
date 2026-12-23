/*
 * ProfileIsolation.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../lib/VCMIDirs.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <string>

#ifndef VCMI_WINDOWS
#include <pwd.h>
#include <unistd.h>
#endif

/// Tests and inspection tools load the engine library, which writes settings, logs, caches and saves
/// into the user's profile. They may do so only below a directory that the caller names explicitly.
namespace profileIsolation
{
inline constexpr const char * ROOT_VARIABLE = "NH_ISOLATED_PROFILE_ROOT";

inline boost::filesystem::path readPath(const char * variable)
{
#ifdef VCMI_WINDOWS
	const std::string narrow(variable);
	const wchar_t * value = _wgetenv(std::wstring(narrow.begin(), narrow.end()).c_str());
#else
	const char * value = std::getenv(variable);
#endif
	return value ? boost::filesystem::path(value) : boost::filesystem::path();
}

/// The account's own home, whatever HOME says. Empty when the system does not name one.
inline boost::filesystem::path accountHome()
{
#ifdef VCMI_WINDOWS
	return readPath("USERPROFILE");
#else
	const auto * account = getpwuid(getuid());
	return account && account->pw_dir ? boost::filesystem::path(account->pw_dir) : boost::filesystem::path();
#endif
}

/// Resolves symbolic links first, so that a link inside the root cannot lead out of it.
inline bool isInside(const boost::filesystem::path & root, const boost::filesystem::path & path)
{
	const auto base = boost::filesystem::weakly_canonical(root);
	const auto candidate = boost::filesystem::weakly_canonical(path);
	return std::mismatch(base.begin(), base.end(), candidate.begin(), candidate.end()).first == base.end();
}

/// Points the engine's user directories into the named root. Returns why the run must not start, if so.
/// Creates nothing. Call it before anything uses VCMIDirs::get().
inline std::optional<std::string> refusal()
{
	const auto root = readPath(ROOT_VARIABLE);
	if(root.empty())
		return std::string(ROOT_VARIABLE) + " is not set, so this program would write into your own game profile.\n"
			"Set it to an empty directory made for this run.";
	boost::system::error_code error;
	if(!root.is_absolute() || !boost::filesystem::is_directory(root, error))
		return std::string(ROOT_VARIABLE) + " must be the absolute path of an existing directory: " + root.string();
	const auto home = accountHome();
	if(!home.empty() && isInside(root, home))
		return std::string(ROOT_VARIABLE) + " must not be your home directory or contain it: " + root.string();

#ifdef VCMI_WINDOWS
	VCMIDirs::placeUserDirectories(root);
#else
	const auto currentHome = readPath("HOME");
	if(currentHome.empty() || !isInside(root, currentHome))
		setenv("HOME", root.c_str(), 1);
#endif
	const auto & directories = VCMIDirs::uncreated();
	for(const auto & path : {directories.userConfigPath(), directories.userDataPath(), directories.userCachePath(),
		directories.userLogsPath(), directories.userSavePath()})
		if(!isInside(root, path))
			return "This run would use " + path.string() + ", which is outside " + ROOT_VARIABLE + " (" + root.string()
				+ ").\nUnset the XDG_* variables or point them into that directory.";
	return std::nullopt;
}
}
