/* New Horizons bug report log sanitizer. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "BugReportSanitizer.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <regex>
#include <sstream>

namespace bugReport
{
namespace
{
constexpr std::size_t MAX_LINE_BYTES = 4096;

bool isAlnum(char c)
{
	return std::isalnum(static_cast<unsigned char>(c)) != 0;
}

char lower(char c)
{
	return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool isSeparator(char c)
{
	return c == '/' || c == '\\';
}

/// ASCII case-insensitive comparison in which both slashes are the same separator.
bool pathPrefix(const std::string & text, std::size_t at, const std::string & prefix)
{
	if(prefix.empty() || text.size() - at < prefix.size())
		return false;
	for(std::size_t i = 0; i < prefix.size(); ++i)
	{
		const char a = text[at + i];
		const char b = prefix[i];
		if(isSeparator(a) != isSeparator(b) || (!isSeparator(a) && lower(a) != lower(b)))
			return false;
	}
	return true;
}

/// Folders of an installation or profile whose contents identify game data, not
/// a person. A foreign absolute path keeps its tail from the first of these.
bool isGameFolder(const std::string & component)
{
	static const std::array<const char *, 15> KNOWN = {"mods", "config", "data", "maps", "saves", "mp3", "music",
		"sounds", "video", "sprites", "content", "cache", "logs", "crash-reports", "vcmi"};
	std::string folded;
	for(const char c : component)
		folded += lower(c);
	for(const char * known : KNOWN)
		if(folded == known)
			return true;
	return false;
}

/// Length of a "home" prefix at the start of `path`, or 0. Covers the directory
/// this machine reports and the usual per-user roots of any machine.
std::size_t homePrefixLength(const std::string & path, const PrivateTerms & terms)
{
	std::string home = terms.homeDirectory;
	while(home.size() > 1 && isSeparator(home.back()))
		home.pop_back();
	if(home.size() > 3 && pathPrefix(path, 0, home) && (path.size() == home.size() || isSeparator(path[home.size()])))
		return home.size();
	std::size_t start = 0;
	if(path.size() > 2 && path[1] == ':')
		start = 2;
	for(const char * root : {"/home/", "/Users/", "/Documents and Settings/"})
	{
		const std::string prefix(root);
		if(start == 0 && prefix == "/Documents and Settings/")
			continue;
		if(!pathPrefix(path, start, prefix))
			continue;
		auto end = start + prefix.size();
		while(end < path.size() && !isSeparator(path[end]))
			++end;
		return end;
	}
	if(start == 0 && pathPrefix(path, 0, "/root") && (path.size() == 5 || isSeparator(path[5])))
		return 5;
	return 0;
}

std::string redactPath(const std::string & path, const PrivateTerms & terms)
{
	const bool windowsStyle = path.size() > 1 && path[1] == ':';
	if(path.size() > 1 && path[0] == '\\' && path[1] == '\\')
		return "<network-path>";
	if(const auto home = homePrefixLength(path, terms); home != 0)
		return (windowsStyle ? "%USERPROFILE%" : "~") + path.substr(home);
	// Foreign absolute path: the folders above the game's own are the private part.
	std::size_t componentStart = 0;
	std::size_t keepFrom = std::string::npos;
	std::size_t lastSeparator = std::string::npos;
	for(std::size_t i = 0; i <= path.size(); ++i)
	{
		if(i != path.size() && !isSeparator(path[i]))
			continue;
		if(keepFrom == std::string::npos && i > componentStart && componentStart > 0
			&& isGameFolder(path.substr(componentStart, i - componentStart)))
			keepFrom = componentStart - 1;
		if(i != path.size())
			lastSeparator = i;
		componentStart = i + 1;
	}
	if(keepFrom == std::string::npos)
		keepFrom = lastSeparator;
	if(keepFrom == std::string::npos || keepFrom + 1 >= path.size())
		return "<path>";
	return "<path>" + path.substr(keepFrom);
}

bool pathStartsAt(const std::string & line, std::size_t i)
{
	const char previous = i == 0 ? ' ' : line[i - 1];
	if(i + 2 < line.size() && std::isalpha(static_cast<unsigned char>(line[i])) && line[i + 1] == ':'
		&& isSeparator(line[i + 2]) && !isAlnum(previous))
		return true;
	if(i + 2 < line.size() && line[i] == '\\' && line[i + 1] == '\\' && isAlnum(line[i + 2]) && previous != '\\')
		return true;
	if(line[i] != '/' || i + 1 >= line.size())
		return false;
	const char next = line[i + 1];
	if(!isAlnum(next) && next != '.' && next != '_' && next != '~')
		return false;
	return std::string(" \t\"'=(:[,<").find(previous) != std::string::npos;
}

/// Replaces every absolute path. A path inside quotes ends at the closing quote;
/// any other path runs to the end of the line, because folder and account names
/// may contain spaces and nothing else marks where it stops.
std::string redactPaths(const std::string & line, const PrivateTerms & terms)
{
	std::string result;
	std::size_t i = 0;
	while(i < line.size())
	{
		if(!pathStartsAt(line, i))
		{
			result += line[i++];
			continue;
		}
		const char quote = i == 0 ? '\0' : line[i - 1];
		std::size_t end = line.size();
		if(quote == '"' || quote == '\'')
		{
			if(const auto closing = line.find(quote, i); closing != std::string::npos)
				end = closing;
		}
		else
		{
			if(const auto stop = line.find_first_of("\"<>|*?\t", i); stop != std::string::npos)
				end = stop;
			// A second path on the line is judged on its own.
			for(std::size_t next = i + 3; next < end; ++next)
				if(pathStartsAt(line, next))
					end = next;
		}
		result += redactPath(line.substr(i, end - i), terms);
		i = end;
	}
	return result;
}

/// Replaces `name` wherever it stands as a whole word (ASCII case-insensitive).
std::string redactWord(const std::string & line, const std::string & name, const char * placeholder)
{
	if(name.size() < 3)
		return line;
	std::string result;
	std::size_t i = 0;
	while(i < line.size())
	{
		bool match = line.size() - i >= name.size();
		for(std::size_t k = 0; match && k < name.size(); ++k)
			match = lower(line[i + k]) == lower(name[k]);
		if(match && (i == 0 || !isAlnum(line[i - 1])) && (i + name.size() == line.size() || !isAlnum(line[i + name.size()])))
		{
			result += placeholder;
			i += name.size();
		}
		else
			result += line[i++];
	}
	return result;
}

struct Patterns
{
	// Whole-record removal: a credential or account value follows the key.
	const std::regex credential{R"((token|password|passwd|secret|authorization|cookie|bearer|private[ _.-]?key|api[ _-]?key|user[ _]?name|login|e-?mail|host[ _.]?name)["']?\s*[=:])", std::regex::icase};
	const std::regex bearer{R"(bearer\s+[A-Za-z0-9._~+/-]{8,}|gh[pousr]_[A-Za-z0-9]{4,}|github_pat_)", std::regex::icase};
	const std::regex conversation{R"(\bproxy\b|global ?lobby|\bchat\b|settings\s*=)", std::regex::icase};
	const std::regex environmentWord{R"((\benv\b|environ|getenv).*=)", std::regex::icase};
	const std::regex environmentValue{R"(\b(HOME|USER|USERNAME|USERPROFILE|USERDOMAIN|APPDATA|LOCALAPPDATA|PATH|COMPUTERNAME|HOSTNAME|LOGNAME|TEMP|TMP|HOMEPATH|XDG_[A-Z_]+|[A-Za-z_]*PROXY)=)"};
	// Fragment redaction.
	const std::regex url{R"([A-Za-z][A-Za-z0-9+.-]*://[^\s"'<>]+)"};
	const std::regex email{R"([A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+)"};
	const std::regex ipv4{R"(\b([0-9]{1,3}\.){3}[0-9]{1,3}\b)"};
	const std::regex ipv6{R"(\b(?![0-9]{1,2}:[0-9]{2}:[0-9]{2}\b)([0-9A-Fa-f]{1,4}:){2,7}[0-9A-Fa-f:]*|\b[0-9A-Fa-f]{1,4}::[0-9A-Fa-f]{1,4}\b)"};
	const std::regex identifier{R"([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f-]*|\b[0-9a-f]{32,}\b)", std::regex::icase};
	const std::regex quotedName{R"((name\s*=\s*)('[^']*'|"[^"]*"))", std::regex::icase};
	const std::regex clientPlayer{R"((Client [0-9]+ player: ).*)"};
	const std::regex networkContext{R"(\b(host|proxy|connect[a-z]*|resolving|dns|remote|socket|endpoint|peer|server address)\b)", std::regex::icase};
	const std::regex hostPort{R"(\b[A-Za-z0-9][A-Za-z0-9.-]*:[0-9]{2,5}\b)"};
	const std::regex dottedName{R"(\b[A-Za-z][A-Za-z0-9-]*(\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,24}\b)"};
};

const Patterns & patterns()
{
	static const Patterns instance;
	return instance;
}

/// Dotted names that end like a file are not hosts: "NH_Client.exe", "settings.json".
bool looksLikeFile(const std::string & name)
{
	static const std::array<const char *, 24> EXTENSIONS = {"exe", "dll", "so", "dylib", "dmp", "pdb", "map", "json", "txt",
		"log", "lod", "snd", "vid", "pak", "zip", "png", "bmp", "pcx", "def", "wav", "ogg", "ttf", "ini", "cfg"};
	const auto dot = name.rfind('.');
	std::string extension;
	for(std::size_t i = dot + 1; i < name.size(); ++i)
		extension += lower(name[i]);
	for(const char * known : EXTENSIONS)
		if(extension == known)
			return true;
	return false;
}

std::string redactHosts(const std::string & content)
{
	const auto & p = patterns();
	std::string step;
	auto begin = std::sregex_iterator(content.begin(), content.end(), p.hostPort);
	std::size_t copied = 0;
	for(auto it = begin; it != std::sregex_iterator(); ++it)
	{
		const std::string found = it->str();
		step += content.substr(copied, it->position() - copied);
		step += found.rfind("localhost:", 0) == 0 ? found : "<host>" + found.substr(found.rfind(':'));
		copied = it->position() + it->length();
	}
	step += content.substr(copied);
	std::string result;
	copied = 0;
	for(auto it = std::sregex_iterator(step.begin(), step.end(), p.dottedName); it != std::sregex_iterator(); ++it)
	{
		const std::string found = it->str();
		result += step.substr(copied, it->position() - copied);
		result += looksLikeFile(found) ? found : std::string("<host>");
		copied = it->position() + it->length();
	}
	return result + step.substr(copied);
}

/// "[timestamp] " stays as written; only the text after it is examined.
std::size_t timestampLength(const std::string & line)
{
	if(line.size() < 3 || line.front() != '[' || !std::isdigit(static_cast<unsigned char>(line[1])))
		return 0;
	const auto close = line.find(']');
	return close == std::string::npos || close > 40 ? 0 : close + 1;
}
}

PrivateTerms environmentPrivateTerms()
{
	PrivateTerms terms;
	const auto read = [](const char * name)
	{
		const char * value = std::getenv(name);
		return value ? std::string(value) : std::string();
	};
	terms.homeDirectory = read("USERPROFILE");
	if(terms.homeDirectory.empty())
		terms.homeDirectory = read("HOME");
	for(const char * name : {"USER", "USERNAME", "LOGNAME", "COMPUTERNAME", "HOSTNAME"})
		if(const auto value = read(name); !value.empty())
			terms.names.push_back(value);
	return terms;
}

std::string sanitizeLine(const std::string & line, const PrivateTerms & terms, bool & removed)
{
	removed = true;
	if(line.size() > MAX_LINE_BYTES)
		return REMOVED_RECORD;
	const auto prefix = timestampLength(line);
	std::string content = line.substr(prefix);
	try
	{
		const auto & p = patterns();
		// An address goes first: its query string must not decide the fate of the record.
		content = std::regex_replace(content, p.url, "<url>");
		for(const std::regex * whole : {&p.credential, &p.bearer, &p.conversation, &p.environmentWord, &p.environmentValue})
			if(std::regex_search(content, *whole))
				return REMOVED_RECORD;
		content = std::regex_replace(content, p.email, "<email>");
		content = redactPaths(content, terms);
		content = std::regex_replace(content, p.ipv4, "<ip>");
		content = std::regex_replace(content, p.ipv6, "<ip>");
		content = std::regex_replace(content, p.identifier, "<id>");
		content = std::regex_replace(content, p.quotedName, "$1'<name>'");
		content = std::regex_replace(content, p.clientPlayer, "$1<name>");
		if(std::regex_search(content, p.networkContext))
			content = redactHosts(content);
	}
	catch(const std::regex_error &)
	{
		// A record too complex to judge is not shared.
		return REMOVED_RECORD;
	}
	// Longest first, so "alice-pc" is not left as "<user>-pc".
	auto names = terms.names;
	std::sort(names.begin(), names.end(), [](const std::string & left, const std::string & right) { return left.size() > right.size(); });
	for(const auto & name : names)
		content = redactWord(content, name, "<user>");
	removed = false;
	return line.substr(0, prefix) + content;
}

std::string sanitizeLog(const std::string & text, const PrivateTerms & terms)
{
	std::istringstream input(text);
	std::ostringstream output;
	std::string line;
	bool removingRecord = false;
	std::size_t removedRun = 0;
	const auto flushRemoved = [&output, &removedRun]
	{
		if(removedRun == 1)
			output << REMOVED_RECORD << '\n';
		else if(removedRun > 1)
			output << '[' << removedRun << " potentially sensitive records removed]\n";
		removedRun = 0;
	};
	while(std::getline(input, line))
	{
		if(!line.empty() && line.back() == '\r')
			line.pop_back();
		const bool continuation = line.empty() || line.front() != '[';
		bool removed = continuation && removingRecord;
		std::string cleaned;
		if(!removed)
			cleaned = sanitizeLine(line, terms, removed);
		if(!continuation || removed)
			removingRecord = removed;
		if(removed)
		{
			++removedRun;
			continue;
		}
		flushRemoved();
		output << cleaned << '\n';
	}
	flushRemoved();
	return output.str();
}

std::string sanitizeLog(const std::string & text)
{
	return sanitizeLog(text, environmentPrivateTerms());
}
}
