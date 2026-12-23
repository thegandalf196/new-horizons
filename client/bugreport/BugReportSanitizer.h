/* New Horizons bug report log sanitizer. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <string>
#include <vector>

namespace bugReport
{
/// What this machine knows to be private, beyond what the text patterns find.
struct PrivateTerms
{
	/// Home or profile directory; replaced by "~" or "%USERPROFILE%" inside paths.
	std::string homeDirectory;
	/// Account name, machine name and configured player name; replaced wherever
	/// they stand as a whole word. Names shorter than three bytes are ignored.
	std::vector<std::string> names;
};

/// Reads the account, machine and home directory from the process environment.
PrivateTerms environmentPrivateTerms();

inline constexpr const char * REMOVED_RECORD = "[potentially sensitive record removed]";

/// Redacts one log line. Private fragments (home directory, foreign absolute
/// paths, addresses, identifiers, quoted names) are replaced by placeholders and
/// the rest of the line is kept. `removed` is set, and REMOVED_RECORD returned,
/// when the line carries a credential, an environment value, a settings dump or
/// lobby/chat text, or cannot be judged (over 4096 bytes).
std::string sanitizeLine(const std::string & line, const PrivateTerms & terms, bool & removed);

/// Best-effort filtering of a whole log; the user must review before sharing.
/// Continuation lines of a removed record are removed with it.
std::string sanitizeLog(const std::string & text, const PrivateTerms & terms);
std::string sanitizeLog(const std::string & text);
}
