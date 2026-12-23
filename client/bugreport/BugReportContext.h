/* New Horizons bug report session facts. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BugReportSanitizer.h"

#include <utility>

namespace bugReport
{
/// Log records the game writes for the report (see BugReportTrail.h). The text
/// after the mark is "Key: value" for context and a short phrase for an action.
inline constexpr const char * CONTEXT_MARK = "Report context: ";
inline constexpr const char * ACTION_MARK = "Report action: ";
inline constexpr std::size_t RECENT_ACTIONS = 8;

/// What a session's log says about the game it ran and how it ended.
struct SessionFacts
{
	/// Latest value of each context key, in the order the keys first appeared.
	std::vector<std::pair<std::string, std::string>> context;
	/// The last RECENT_ACTIONS actions, oldest first, as "HH:MM:SS phrase".
	std::vector<std::string> actions;
	/// "EXCEPTION_ACCESS_VIOLATION (0xC0000005)" or "SIGSEGV (signal 11), ..."; empty when no crash was recorded.
	std::string crash;
	/// "module+0xOFFSET" of the fault, when the handler could name it.
	std::string crashLocation;
	/// The "Crash stack:" frames as logged.
	std::string crashStack;
	/// Save the session last loaded, as the game names it ("Saves/.../Quicksave").
	std::string loadedSave;
};

/// Reads the facts from a whole session log. Every value is sanitized like a log line.
SessionFacts readSessionFacts(const std::string & sessionLog, const PrivateTerms & terms);

/// "access violation", "segmentation fault"...; empty when no crash was recorded.
std::string crashKind(const SessionFacts & facts);

/// Lines for the report's "Game context" section; empty when nothing is known.
std::string contextText(const SessionFacts & facts);

/// A title that says what is known: "Crash: access violation in
/// NH_Client.exe+0x1a2b3c after quickload", or the last action before an
/// unexplained exit. At most 120 bytes.
std::string suggestedTitle(const SessionFacts & facts);
}
