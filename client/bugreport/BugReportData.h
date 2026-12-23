/*
 * BugReportData.h, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once
#include "BugReportContext.h"
#include "BugReportSanitizer.h"
#include <boost/filesystem/path.hpp>
#include <cstdint>
#include <string>

namespace bugReport
{
/// The session's log as written, for local reading only: both retained segments
/// of a captured session, or the final 4 MiB of an ordinary client log.
std::string readSessionLog(const boost::filesystem::path & file);
/// Read only on explicit attachment consent. Selected and sanitized to LOG_BUDGET_BYTES.
std::string readSanitizedLog(const boost::filesystem::path & file, const PrivateTerms & terms);
std::string readSanitizedLog(const boost::filesystem::path & file);

/// Files on this machine that would help a report. Nothing is read or uploaded;
/// the paths are shown to the player, who decides whether to attach them.
struct Attachments
{
	boost::filesystem::path crashDump;
	boost::filesystem::path save;
};
/// The newest "*_crashinfo.dmp" in `logsDirectory` written at or after
/// `notBeforeSeconds` (Unix time; 0 accepts any), and the save the session last
/// loaded ("Saves/<game>/<name>"), resolved under `savesDirectory`.
Attachments findAttachments(const boost::filesystem::path & logsDirectory, const boost::filesystem::path & savesDirectory,
	const SessionFacts & facts, std::int64_t notBeforeSeconds);
/// Short instructions naming the files; empty when there is nothing to attach.
/// A path under `homeDirectory` is written from "~" or "%USERPROFILE%", which
/// the file manager understands and a screenshot of the form can show.
std::string attachmentText(const Attachments & attachments, const std::string & homeDirectory = {});

/// Atomically create a NEW destination directory; write reviewed-report.txt
/// inside it. Parent must exist. Never overwrite an existing directory/file.
bool dismissSession(const boost::filesystem::path & directory);
bool saveReviewedLog(const boost::filesystem::path & file, const std::string & text);
}
