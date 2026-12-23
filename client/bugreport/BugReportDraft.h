/* New Horizons bug report draft. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <array>
#include <string>

namespace bugReport
{
struct Draft
{
	std::array<std::string, 5> fields;
	std::string version;
	std::string kind;
	std::string reporterVersion;
	std::string buildInfo;
	// Only explicitly reviewed, consented text belongs here; never a log path.
	std::string reviewedLog = {};
	// Crash named by the previous session's own record ("access violation in
	// NH_Client.exe+0x1a2b"); empty when the cause is unknown.
	std::string crashSummary = {};
	// Sanitized facts about the game: map, date, rules, screen, recent actions.
	std::string context = {};
	// Local files the reporter was asked to attach; names only, never a path.
	std::string attachmentNote = {};
};

// Contains reviewed report text, including the optional user-approved log.
std::string issueBody(const Draft & draft);
std::string issueURL(const Draft & draft, bool includeBody = true);
std::string validationError(const Draft & draft, bool allowClipboard = false);
// Large reports require an exact, successfully copied body before title-only handoff.
std::string issueHandoffURL(const Draft & draft, const std::string & copiedBody);
}
