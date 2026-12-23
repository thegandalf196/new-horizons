/* New Horizons bug report log selection. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BugReportSanitizer.h"

namespace bugReport
{
/// GitHub refuses an issue body over 65,536 characters. The log excerpt leaves
/// room for the report fields (five of 1,200 bytes), game context and wrapping.
inline constexpr std::size_t LOG_BUDGET_BYTES = 48 * 1024;
/// Records before the end of the session that are kept at every level.
inline constexpr std::size_t LOG_TAIL_RECORDS = 150;

struct LogSelection
{
	/// Sanitized excerpt in session order, with a summary line and omission marks.
	std::string text;
	std::size_t sessionLines = 0;
	std::size_t keptLines = 0;
};

/// Chooses what a report can carry from one session's log, in this order: the
/// last `tailRecords` records as written, every ERROR and WARN (a message that
/// repeats is kept three times), INFO, then older detail that is not repetitive.
/// Every gap is marked with the number of lines left out and their levels.
LogSelection selectLog(const std::string & sessionLog, const PrivateTerms & terms,
	std::size_t budgetBytes = LOG_BUDGET_BYTES, std::size_t tailRecords = LOG_TAIL_RECORDS);
}
