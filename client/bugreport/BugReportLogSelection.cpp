/* New Horizons bug report log selection. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "BugReportLogSelection.h"

#include <array>
#include <cctype>
#include <map>

namespace bugReport
{
namespace
{
enum class Level { TRACE, DEBUG, INFO, WARN, ERROR_LEVEL, COUNT };
constexpr std::array<const char *, 5> LEVEL_NAMES = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR"};

/// Why a record was kept; a lower value is given up later when space runs out.
enum class Reason { TAIL, PROBLEM, INFO, DETAIL, NONE };

struct Record
{
	std::string raw;
	std::string message; // text after the timestamp, for repeat counting
	Level level = Level::INFO;
	std::size_t lines = 1;
	Reason reason = Reason::NONE;
	bool sanitized = false;
	std::string clean;
};

std::size_t timestampEnd(const std::string & line)
{
	if(line.size() < 3 || line.front() != '[' || !std::isdigit(static_cast<unsigned char>(line[1])))
		return 0;
	const auto close = line.find(']');
	return close == std::string::npos || close > 40 ? 0 : close + 1;
}

/// The level is the first word after the timestamp; text without one counts as INFO.
Level levelOf(const std::string & message)
{
	const auto start = message.find_first_not_of(' ');
	if(start == std::string::npos)
		return Level::INFO;
	const auto word = message.substr(start, message.find(' ', start) - start);
	for(std::size_t i = 0; i < LEVEL_NAMES.size(); ++i)
		if(word == LEVEL_NAMES[i])
			return static_cast<Level>(i);
	return Level::INFO;
}

std::vector<Record> parse(const std::string & text)
{
	std::vector<Record> records;
	std::size_t at = 0;
	while(at < text.size())
	{
		auto end = text.find('\n', at);
		if(end == std::string::npos)
			end = text.size();
		std::string line = text.substr(at, end - at);
		at = end + 1;
		if(!line.empty() && line.back() == '\r')
			line.pop_back();
		if(!records.empty() && (line.empty() || line.front() != '['))
		{
			records.back().raw += '\n' + line;
			++records.back().lines;
			continue;
		}
		Record record;
		record.message = line.substr(timestampEnd(line));
		record.level = levelOf(record.message);
		record.raw = std::move(line);
		records.push_back(std::move(record));
	}
	return records;
}

/// Numbers differ between repeats of the same message ("Building widget 12").
std::string shape(const std::string & message)
{
	std::string result;
	for(const char c : message)
		if(!std::isdigit(static_cast<unsigned char>(c)))
			result += c;
	return result;
}

const std::string & clean(Record & record, const PrivateTerms & terms)
{
	if(!record.sanitized)
	{
		record.clean = sanitizeLog(record.raw, terms);
		record.sanitized = true;
	}
	return record.clean;
}

std::string omission(const std::array<std::size_t, 5> & lines)
{
	std::size_t total = 0;
	std::string detail;
	for(std::size_t i = lines.size(); i-- > 0;)
	{
		if(lines[i] == 0)
			continue;
		total += lines[i];
		detail += (detail.empty() ? "" : ", ") + std::to_string(lines[i]) + " " + LEVEL_NAMES[i];
	}
	return "[... " + std::to_string(total) + (total == 1 ? " line" : " lines") + " omitted: " + detail + "]\n";
}

LogSelection assemble(std::vector<Record> & records, const PrivateTerms & terms)
{
	LogSelection result;
	std::array<std::size_t, 5> gap{};
	std::array<std::size_t, 5> dropped{};
	std::string body;
	const auto closeGap = [&gap, &body]
	{
		for(const auto count : gap)
		{
			if(count == 0)
				continue;
			body += omission(gap);
			break;
		}
		gap = {};
	};
	for(auto & record : records)
	{
		result.sessionLines += record.lines;
		if(record.reason == Reason::NONE)
		{
			gap[static_cast<std::size_t>(record.level)] += record.lines;
			dropped[static_cast<std::size_t>(record.level)] += record.lines;
			continue;
		}
		closeGap();
		body += clean(record, terms);
		result.keptLines += record.lines;
	}
	closeGap();
	std::string summary = "[log selection: " + std::to_string(result.sessionLines) + " lines in this session's log, "
		+ std::to_string(result.keptLines) + " kept";
	for(std::size_t i = dropped.size(); i-- > 0;)
		if(dropped[i] != 0)
			summary += ", " + std::to_string(dropped[i]) + " " + LEVEL_NAMES[i] + " omitted";
	result.text = summary + "]\n" + body;
	return result;
}
}

LogSelection selectLog(const std::string & sessionLog, const PrivateTerms & terms, std::size_t budgetBytes, std::size_t tailRecords)
{
	auto records = parse(sessionLog);
	std::size_t used = 0;
	const auto keep = [&](Record & record, Reason reason, std::size_t limit)
	{
		if(record.reason != Reason::NONE)
			return true;
		const auto size = clean(record, terms).size();
		if(used + size > limit)
			return false;
		used += size;
		record.reason = reason;
		return true;
	};

	// 1. The end of the session, as written.
	for(std::size_t i = records.size(), taken = 0; i-- > 0 && taken < tailRecords; ++taken)
		if(!keep(records[i], Reason::TAIL, budgetBytes / 2))
			break;

	// 2. Every problem the session reported; a repeating one is kept three times.
	std::map<std::string, int> repeats;
	for(auto & record : records)
		if(record.level >= Level::WARN && record.reason != Reason::NONE)
			++repeats[shape(record.message)];
	for(std::size_t i = records.size(); i-- > 0;)
	{
		auto & record = records[i];
		if(record.level < Level::WARN || record.reason != Reason::NONE)
			continue;
		if(repeats[shape(record.message)] >= 3)
			continue;
		if(keep(record, Reason::PROBLEM, budgetBytes * 8 / 10))
			++repeats[shape(record.message)];
	}

	// 3. INFO: start-up identity first, then the most recent.
	std::size_t opening = 0;
	for(auto & record : records)
	{
		if(record.level != Level::INFO)
			continue;
		if(++opening > 60 || !keep(record, Reason::INFO, budgetBytes * 9 / 10))
			break;
	}
	for(std::size_t i = records.size(); i-- > 0;)
		if(records[i].level == Level::INFO && !keep(records[i], Reason::INFO, budgetBytes * 9 / 10))
			break;

	// 4. Older detail next to the end, leaving out messages the session repeats.
	std::map<std::string, int> frequency;
	for(const auto & record : records)
		if(record.level < Level::INFO)
			++frequency[shape(record.message)];
	for(std::size_t i = records.size(); i-- > 0;)
	{
		auto & record = records[i];
		if(record.reason != Reason::NONE || record.level >= Level::INFO || frequency[shape(record.message)] >= 20)
			continue;
		if(!keep(record, Reason::DETAIL, budgetBytes * 9 / 10))
			break;
	}

	// Omission marks take room too: give up the oldest of the least important.
	auto result = assemble(records, terms);
	for(const Reason reason : {Reason::DETAIL, Reason::INFO, Reason::PROBLEM, Reason::TAIL})
	{
		for(std::size_t i = 0; i < records.size() && result.text.size() > budgetBytes;)
		{
			std::size_t released = 0;
			for(; i < records.size() && released < 8; ++i)
			{
				if(records[i].reason != reason)
					continue;
				records[i].reason = Reason::NONE;
				++released;
			}
			if(released != 0)
				result = assemble(records, terms);
		}
	}
	return result;
}
}
