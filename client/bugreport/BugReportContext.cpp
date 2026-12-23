/* New Horizons bug report session facts. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "BugReportContext.h"

#include <cctype>

namespace bugReport
{
namespace
{
/// Text after `mark` on a line that carries it, sanitized; empty otherwise.
std::string valueAfter(const std::string & line, const std::string & mark, const PrivateTerms & terms)
{
	const auto at = line.find(mark);
	if(at == std::string::npos)
		return {};
	bool removed = false;
	const auto value = sanitizeLine(line.substr(at + mark.size()), terms, removed);
	return removed ? std::string() : value;
}

/// "[2026-12-21 22:09:18.352] ..." gives "22:09:18".
std::string timeOfDay(const std::string & line)
{
	if(line.size() < 21 || line[0] != '[' || line[11] != ' ' || line[14] != ':' || line[17] != ':')
		return {};
	return line.substr(12, 8);
}

void setContext(SessionFacts & facts, const std::string & key, const std::string & value)
{
	for(auto & entry : facts.context)
	{
		if(entry.first != key)
			continue;
		entry.second = value;
		return;
	}
	facts.context.emplace_back(key, value);
}

/// The phrase without the leading time.
std::string actionPhrase(const std::string & action)
{
	const bool timed = action.size() > 9 && action[2] == ':' && action[5] == ':' && action[8] == ' ';
	return timed ? action.substr(9) : action;
}

bool startsWith(const std::string & text, const std::string & prefix)
{
	return text.compare(0, prefix.size(), prefix) == 0;
}
}

SessionFacts readSessionFacts(const std::string & sessionLog, const PrivateTerms & terms)
{
	SessionFacts facts;
	bool battleOpen = false;
	bool battleKnown = false;
	std::size_t at = 0;
	while(at < sessionLog.size())
	{
		auto end = sessionLog.find('\n', at);
		if(end == std::string::npos)
			end = sessionLog.size();
		std::string line = sessionLog.substr(at, end - at);
		at = end + 1;
		if(!line.empty() && line.back() == '\r')
			line.pop_back();
		if(line.size() > 1024)
			continue;

		if(const auto context = valueAfter(line, CONTEXT_MARK, terms); !context.empty())
		{
			const auto colon = context.find(": ");
			if(colon != std::string::npos && colon != 0)
				setContext(facts, context.substr(0, colon), context.substr(colon + 2));
		}
		else if(const auto action = valueAfter(line, ACTION_MARK, terms); !action.empty())
		{
			if(startsWith(action, "battle start"))
				battleOpen = battleKnown = true;
			else if(startsWith(action, "battle end") || startsWith(action, "game "))
			{
				battleOpen = false;
				battleKnown = true;
			}
			if(startsWith(action, "game load ") || startsWith(action, "quickload "))
				facts.loadedSave = action.substr(action.find(' ', 5) + 1);
			const auto time = timeOfDay(line);
			facts.actions.push_back(time.empty() ? action : time + " " + action);
			if(facts.actions.size() > RECENT_ACTIONS)
				facts.actions.erase(facts.actions.begin());
		}
		else if(const auto renderer = valueAfter(line, "Created renderer ", terms); !renderer.empty())
			setContext(facts, "Renderer", renderer);
		else if(const auto location = valueAfter(line, "Crash location: ", terms); !location.empty())
			facts.crashLocation = location;
		else if(const auto stack = valueAfter(line, "Crash stack: ", terms); !stack.empty())
			facts.crashStack = stack;
		else if(const auto crash = valueAfter(line, " - Crash: ", terms); !crash.empty())
			facts.crash = crash;
	}
	if(battleKnown)
		setContext(facts, "Battle open", battleOpen ? "yes" : "no");
	return facts;
}

std::string crashKind(const SessionFacts & facts)
{
	if(facts.crash.empty())
		return {};
	std::string name = facts.crash.substr(0, facts.crash.find_first_of(" ,("));
	if(name == "SIGSEGV")
		return "segmentation fault";
	if(name == "SIGABRT")
		return "abort";
	if(name == "SIGFPE")
		return "arithmetic fault";
	if(name == "SIGILL")
		return "illegal instruction";
	if(name == "SIGBUS")
		return "bus error";
	if(startsWith(name, "EXCEPTION_"))
		name.erase(0, 10);
	if(name.empty() || name == "UNKNOWN")
		return "unknown exception";
	for(auto & c : name)
		c = c == '_' ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return name;
}

std::string contextText(const SessionFacts & facts)
{
	std::string result;
	for(const auto & entry : facts.context)
		result += entry.first + ": " + entry.second + "\n";
	if(!facts.crashStack.empty())
		result += "Crash stack: " + facts.crashStack + "\n";
	if(!facts.actions.empty())
	{
		result += "Recent actions:";
		for(const auto & action : facts.actions)
			result += "\n- " + action;
		result += "\n";
	}
	return result;
}

std::string suggestedTitle(const SessionFacts & facts)
{
	// A load a moment before the end explains more than the turn it started,
	// and the player's own request more than the load that followed it.
	std::string last;
	bool loadFound = false;
	for(std::size_t i = facts.actions.size(), seen = 0; i-- > 0 && seen < 4; ++seen)
	{
		const auto phrase = actionPhrase(facts.actions[i]);
		if(last.empty())
			last = phrase;
		const bool quickload = startsWith(phrase, "quickload");
		if(quickload || (!loadFound && startsWith(phrase, "game load")))
		{
			last = phrase;
			loadFound = true;
		}
		if(quickload)
			break;
	}
	// Details after the first words ("quickload Saves/x", "turn start, month 1...") stay in the context section.
	if(startsWith(last, "quickload") || startsWith(last, "quicksave"))
		last.resize(9);
	else if(startsWith(last, "game load"))
		last.resize(9);
	else if(const auto comma = last.find(','); comma != std::string::npos)
		last.resize(comma);

	std::string title;
	if(const auto kind = crashKind(facts); !kind.empty())
	{
		title = "Crash: " + kind;
		if(!facts.crashLocation.empty())
			title += " in " + facts.crashLocation;
	}
	else
		title = "Unexpected session exit";
	if(!last.empty())
		title += " after " + last;
	if(title.size() > 120)
		title.resize(120);
	return title;
}
}
