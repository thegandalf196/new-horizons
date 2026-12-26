/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../../lib/StdInc.h"
#include "../bugreport/BugReportContext.h"
#include "../bugreport/BugReportData.h"
#include "../bugreport/BugReportLogSelection.h"
#include "../../lib/CrashLocation.h"
#include <boost/filesystem.hpp>
#include <boost/filesystem/fstream.hpp>

#include <cstdio>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace
{
void fail(const char * expression, int line)
{
	throw std::runtime_error("Bug report data check failed at line " + std::to_string(line) + ": " + expression);
}

#define CHECK(condition) do { if(!(condition)) fail(#condition, __LINE__); } while(false)

bool has(const std::string & text, const std::string & part)
{
	return text.find(part) != std::string::npos;
}

std::size_t count(const std::string & text, const std::string & part)
{
	std::size_t result = 0;
	for(auto at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size()))
		++result;
	return result;
}

bugReport::PrivateTerms terms()
{
	bugReport::PrivateTerms result;
	result.homeDirectory = "C:\\Users\\alice";
	result.names = {"alice", "ALICE-PC", "Zoë"};
	return result;
}

std::string clean(const std::string & line)
{
	bool removed = false;
	return bugReport::sanitizeLine(line, terms(), removed);
}

bool removedLine(const std::string & line)
{
	bool removed = false;
	bugReport::sanitizeLine(line, terms(), removed);
	return removed;
}

// Records of the kinds the first public crash report lost: each named a player
// in a type name or carried a slash, and the old filter dropped the whole line.
void diagnosticRecordsSurvive()
{
	const std::string stamp = "[2026-12-21 22:09:18.352] ";
	for(const char * line : {
		"TRACE network [runServer] - Sending a pack of type struct PlayerStartsTurn",
		"TRACE network [runNetwork] - Received CPack of type struct PlayerEndsTurn",
		"TRACE network [runNetwork] - Sending a request \"struct PlayerMessage\". It'll have an ID=8.",
		"TRACE global [runServer] - Message struct PlayerCheated successfully applied!",
		"INFO network [runNetwork] - Preparing interface for player blue",
		"INFO network [runNetwork] - Player blue will be lead by HorizonsAI",
		"INFO network [runNetwork] - Preparing environment for player neutral",
		"DEBUG global [runServer] - Player color 1 will be controlled from connection 1",
		"TRACE global [MainGUI] - Playing music file Music/AITheme0",
		"TRACE global [MainGUI] - Found music file MUSIC/SECRETTHEME",
		"TRACE global [MainGUI] - loading ./config/schemas/lobbyProtocol/serverLogin.json",
		"TRACE global [MainGUI] - 		Loading resource at Data/H3ab_bmp.lod",
		"TRACE mod [MainGUI] - registered 'playerColor.red' as core:0",
		"TRACE mod [initialize] - Resolved obstacle id: 12",
		"TRACE global [runServer] - Making action: {BattleAction: side '0', stackNumber '3', actionType '6', target {12,0@5,}}",
		"TRACE global [runServer] - Entering void QueriesProcessor::popQuery(PlayerColor, QueryPtr): player='1', query='x'",
		"INFO global [runServer] - Open map file: MAPS/All for One",
		"INFO global [runServer] - Connection 1 will handle 4 player: -1 0 1 2 ",
		"DEBUG network [runNetwork] - Server gives turn to blue",
		"ERROR global [runNetwork] - Attempt to read from 0x0000000000000000",
		"ERROR global [runNetwork] - Crash: EXCEPTION_ACCESS_VIOLATION (0xC0000005)",
		"ERROR global [runNetwork] - Crash location: NH_Client.exe+0x1a2b3c",
		"ERROR global [runNetwork] - Crash stack: NH_Client.exe+0x1a2b3c vcmi.dll+0x55e21 KERNEL32.DLL+0x17374 ntdll.dll+0x4cc91",
		"INFO global [MainGUI] - Report action: quickload Saves/All for One 2026-12-11 2/Quicksave",
		"INFO global [MainGUI] - Report context: Date: month 1, week 2, day 3 (day 10)",
		"ERROR global [runNetwork] - Thread ID: 18636"})
	{
		CHECK(!removedLine(stamp + line));
		CHECK(clean(stamp + line) == stamp + line);
	}

	// The record that says where the dump is keeps everything but the account.
	const auto dump = clean(stamp + "ERROR global [runNetwork] - Crash info will be put in C:\\Users\\alice\\AppData\\Roaming\\vcmi\\logs\\NH_Client.exe_crashinfo.dmp");
	CHECK(dump == stamp + "ERROR global [runNetwork] - Crash info will be put in %USERPROFILE%\\AppData\\Roaming\\vcmi\\logs\\NH_Client.exe_crashinfo.dmp");
	CHECK(clean("[x] The log file will be saved to \"/home/alice/.local/share/vcmi/VCMI_Client_log.txt\"")
		== "[x] The log file will be saved to \"~/.local/share/vcmi/VCMI_Client_log.txt\"");
}

void pathsLoseOnlyTheirPrivatePart()
{
	// Another account's profile, a name with spaces, either slash.
	CHECK(clean("[x] loading C:\\Users\\Bob Stone\\Saved Games\\x.json") == "[x] loading %USERPROFILE%\\Saved Games\\x.json");
	CHECK(clean("[x] loading C:/Users/bob/vcmi/settings.json") == "[x] loading %USERPROFILE%/vcmi/settings.json");
	CHECK(clean("[x] loading /Users/bob/Library/x.json") == "[x] loading ~/Library/x.json");
	CHECK(clean("[x] loading /home/Zoë Documents/private") == "[x] loading ~/private");
	// A foreign absolute path keeps the game's own folders, or only the file name.
	CHECK(clean("[x] loading D:\\Games\\Private Folder\\Mods\\new-horizons\\mod.json") == "[x] loading <path>\\Mods\\new-horizons\\mod.json");
	CHECK(clean("[x] path \"/opt/private name/thing\" opened") == "[x] path \"<path>/thing\" opened");
	CHECK(clean("[x] share \\\\fileserver\\games\\x") == "[x] share <network-path>");
	// Two paths on one line are judged separately.
	const auto two = clean("[x] home /home/alice/game\\save C:\\Users\\alice\\game\\save");
	CHECK(!has(two, "alice"));
	CHECK(has(two, "~/game") && has(two, "%USERPROFILE%\\game\\save"));
	// Relative resource paths and ratios are not paths to hide.
	CHECK(clean("[x] Sprites/lobby/iconFolder.png 5/10") == "[x] Sprites/lobby/iconFolder.png 5/10");
}

void sensitiveFragmentsAreRedacted()
{
	CHECK(clean("[x] fetching https://host.invalid/private?token=hidden now") == "[x] fetching <url> now");
	CHECK(clean("[x] peer 192.168.1.2 mail carol@example.invalid") == "[x] peer <ip> mail <email>");
	CHECK(clean("[x] IPv6 fe80::1234 and 2001:db8:0:1:2:3:4:5") == "[x] IPv6 <ip> and <ip>");
	CHECK(clean("[x] UUID: aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee done") == "[x] UUID: <id> done");
	CHECK(clean("[x] digest 0123456789abcdef0123456789abcdef") == "[x] digest <id>");
	CHECK(clean("[x] Player joined lobby: name='Carol Smith', playerId=1") == "[x] Player joined lobby: name='<name>', playerId=1");
	CHECK(clean("[x] Client 1 player: Carol Smith") == "[x] Client 1 player: <name>");
	CHECK(clean("[x] Connecting to play.example.invalid:3030") == "[x] Connecting to <host>:3030");
	CHECK(clean("[x] Resolving host game-server.example.invalid") == "[x] Resolving host <host>");
	CHECK(clean("[x] Connecting to localhost:3030") == "[x] Connecting to localhost:3030");
	// The machine's own account, computer and configured player name, as whole words.
	CHECK(clean("[x] System says: Player Zoë joined from alice-pc as Alice") == "[x] System says: Player <user> joined from <user> as <user>");
	CHECK(clean("[x] malice aforethought") == "[x] malice aforethought");
	// Ordinary text that only resembles an address stays.
	CHECK(clean("[x] at 12:34:56 std::string core:0 v1.8.0 file settings.json") == "[x] at 12:34:56 std::string core:0 v1.8.0 file settings.json");
}

void sensitiveRecordsAreRemoved()
{
	for(const char * line : {
		"[x] password = hunter2",
		"[x] \"token\": \"abc\"",
		"[x] Authorization: Basic abc",
		"[x] header bearer abcdefghijkl",
		"[x] cookie=session",
		"[x] ghp_abcd1234",
		"[x] github_pat_x",
		"[x] api key: 5",
		"[x] private_key: x",
		"[x] username = carol",
		"[x] e-mail: someone",
		"[x] hostname: tower",
		"[x] using proxy for requests",
		"[x] Global lobby account carol",
		"[x] chat carol: hello",
		"[x] settings = {",
		"[x] environment: LANG=C",
		"[x] USERPROFILE=C:\\Users\\carol",
		"[x] HTTPS_PROXY=x"})
		CHECK(removedLine(line));
	CHECK(removedLine("[x] " + std::string(5000, 'a')));
	CHECK(bugReport::sanitizeLog("[x] " + std::string(20000, 'a')).size() < 100);

	// A removed record takes its continuation lines with it; a kept one keeps them.
	const auto dump = bugReport::sanitizeLog("[x] settings = {\n\t\"name\" : \"carol\",\n}\n[x] Battle round 5\n\tdetail line\n", terms());
	CHECK(dump == "[3 potentially sensitive records removed]\n[x] Battle round 5\n\tdetail line\n");
	CHECK(bugReport::sanitizeLog("[x] password = a\n[x] fine\n", terms()) == std::string(bugReport::REMOVED_RECORD) + "\n[x] fine\n");

	// The earlier fixture: nothing it protected may come back.
	const std::string sensitive = "[x] home /home/alice/game\\save C:\\Users\\alice\\game\\save\\n\n"
		"[x] https://host.invalid/private?token=hidden\n[x] password = secret\n"
		"unstructured potentially private continuation\n"
		"[x] peer 192.168.1.2 mail alice@example.invalid\n[x] ghp_private\n"
		"[x] C:\\Users\\Alice Smith\\game\\save\n[x] /home/Zoë Documents/private\n"
		"[x] path \"/opt/private name/data\"\n[x] Player joined name='Alice Smith'\n"
		"[x] Client 1 player: Zoë\n[x] uuid aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee\n"
		"[x] IPv6 fe80::1234\n";
	const auto cleaned = bugReport::sanitizeLog(sensitive, terms());
	for(const auto & forbidden : {"alice", "hidden", "192.168", "secret", "host.invalid", "unstructured", "ghp_private", "Smith", "Zoë", "private name", "bbbb", "fe80"})
		CHECK(!has(cleaned, forbidden));
	CHECK(has(bugReport::sanitizeLog("[2026-10-28 13:22:01.123] INFO global [MainGUI] - Battle round 5\n"), "Battle round 5"));
}

std::string record(int second, const std::string & level, const std::string & message)
{
	char stamp[40];
	std::snprintf(stamp, sizeof(stamp), "[2026-12-21 22:%02d:%02d.000] ", second / 60, second % 60);
	return stamp + level + " global [MainGUI] - " + message + "\n";
}

void selectionKeepsWhatDiagnoses()
{
	std::string session = record(0, "INFO", "Starting New Horizons 0.94.2");
	session += record(1, "INFO", "Created renderer direct3d11");
	session += record(2, "WARN", "Early warning about a missing sound");
	session += record(3, "ERROR", "Early error in a config");
	for(int i = 0; i < 6000; ++i)
	{
		session += record(10 + i / 10, "DEBUG", "Building widget with name item" + std::to_string(i));
		session += record(10 + i / 10, "DEBUG", "totalRedraw requested!");
		if(i % 500 == 0)
			session += record(10 + i / 10, "WARN", "Repeated warning number " + std::to_string(i));
		if(i == 3000)
			session += record(10 + i / 10, "INFO", "Report action: turn start") + record(10 + i / 10, "TRACE", "A single trace\n\twith a continuation line");
	}
	std::string tail;
	for(int i = 0; i < 150; ++i)
		tail += record(3000 + i / 10, i % 3 ? "TRACE" : "DEBUG", "Final step " + std::to_string(i));
	session += tail;
	const std::size_t sessionLines = count(session, "\n");

	const auto selection = bugReport::selectLog(session, terms());
	CHECK(selection.text.size() <= bugReport::LOG_BUDGET_BYTES);
	CHECK(selection.sessionLines == sessionLines);
	// The end of the session is there in full and in order.
	CHECK(has(selection.text, tail));
	CHECK(selection.text.compare(selection.text.size() - tail.size(), tail.size(), tail) == 0);
	// Problems and INFO from the whole session survive, however early.
	for(const char * kept : {"Early warning about a missing sound", "Early error in a config", "Starting New Horizons 0.94.2",
		"Created renderer direct3d11", "Report action: turn start"})
		CHECK(has(selection.text, kept));
	// A warning that repeats is kept three times, newest first.
	CHECK(count(selection.text, "Repeated warning number") == 3);
	CHECK(has(selection.text, "Repeated warning number 5500"));
	// Repetitive detail goes first; a rare record next to the end may stay.
	CHECK(!has(selection.text, "totalRedraw requested!"));
	CHECK(!has(selection.text, "Building widget"));

	// Every omission is counted by level, and the counts add up.
	CHECK(selection.text.rfind("[log selection: " + std::to_string(sessionLines) + " lines in this session's log, "
		+ std::to_string(selection.keptLines) + " kept, ", 0) == 0);
	std::size_t marked = 0;
	for(auto at = selection.text.find("[... "); at != std::string::npos; at = selection.text.find("[... ", at + 1))
		marked += std::stoul(selection.text.substr(at + 5));
	CHECK(marked == sessionLines - selection.keptLines);
	CHECK(has(selection.text, " DEBUG omitted") && has(selection.text, " WARN omitted"));
	CHECK(has(selection.text, " lines omitted: ") && has(selection.text, " DEBUG]"));

	// A short session is carried whole, with nothing marked.
	const auto small = bugReport::selectLog(record(0, "INFO", "a") + record(1, "DEBUG", "b") + record(2, "TRACE", "c"), terms());
	CHECK(small.keptLines == 3 && !has(small.text, "[... ") && has(small.text, " - c\n"));
	CHECK(small.text.rfind("[log selection: 3 lines in this session's log, 3 kept]\n", 0) == 0);

	// A tighter budget still holds and still ends with the session's last record.
	const auto tight = bugReport::selectLog(session, terms(), 4096, 150);
	CHECK(tight.text.size() <= 4096);
	CHECK(has(tight.text, "Final step 149"));

	// Selection sanitizes what it keeps.
	const auto privateTail = bugReport::selectLog(record(0, "ERROR", "cannot open C:\\Users\\alice\\x.json"), terms());
	CHECK(has(privateTail.text, "%USERPROFILE%\\x.json") && !has(privateTail.text, "alice"));
}

void factsAndTitle()
{
	std::string session = record(0, "INFO", "Created renderer direct3d11");
	session += record(1, "INFO", "Report action: game opened");
	session += record(1, "INFO", "Report context: Map: All for One, 72x72, one level");
	session += record(1, "INFO", "Report context: Options: Leadership Hard, Town Development on, March on, Caravans on, Fog of War off, Neutral army size 100%, Recruitment growth 100%");
	session += record(1, "INFO", "Report context: Screen: 1280x720");
	session += record(2, "INFO", "Report action: turn start");
	session += record(2, "INFO", "Report context: Date: month 1, week 1, day 1 (day 1)");
	session += record(3, "INFO", "Report action: battle start");
	session += record(4, "INFO", "Report action: battle end");
	session += record(5, "INFO", "Report action: quickload Saves/All for One 2026-12-11 2/Quicksave");
	session += record(6, "INFO", "Report action: game load Saves/All for One 2026-12-11 2/Quicksave");
	session += record(6, "INFO", "Report context: Date: month 1, week 2, day 3 (day 10)");
	session += record(7, "INFO", "Report action: turn start");

	auto facts = bugReport::readSessionFacts(session, terms());
	CHECK(facts.crash.empty() && bugReport::crashKind(facts).empty());
	CHECK(facts.loadedSave == "Saves/All for One 2026-12-11 2/Quicksave");
	CHECK(bugReport::suggestedTitle(facts) == "Unexpected session exit after quickload");
	const auto text = bugReport::contextText(facts);
	CHECK(has(text, "Renderer: direct3d11\n"));
	CHECK(has(text, "Map: All for One, 72x72, one level\n"));
	CHECK(has(text, "Date: month 1, week 2, day 3 (day 10)\n") && !has(text, "(day 1)"));
	CHECK(has(text, "Battle open: no\n"));
	CHECK(has(text, "Recent actions:\n- 22:00:01 game opened\n"));
	CHECK(has(text, "- 22:00:07 turn start\n"));

	session += record(8, "ERROR", "Disaster happened.");
	session += record(8, "ERROR", "Crash: EXCEPTION_ACCESS_VIOLATION (0xC0000005)");
	session += record(8, "ERROR", "Attempt to read from 0x0000000000000000");
	session += record(8, "ERROR", "Crash location: NH_Client.exe+0x1a2b3c");
	session += record(8, "ERROR", "Crash stack: NH_Client.exe+0x1a2b3c vcmi.dll+0x55e21");
	facts = bugReport::readSessionFacts(session, terms());
	CHECK(bugReport::crashKind(facts) == "access violation");
	CHECK(facts.crashLocation == "NH_Client.exe+0x1a2b3c");
	CHECK(bugReport::suggestedTitle(facts) == "Crash: access violation in NH_Client.exe+0x1a2b3c after quickload");
	CHECK(has(bugReport::contextText(facts), "Crash stack: NH_Client.exe+0x1a2b3c vcmi.dll+0x55e21\n"));

	// Only the eight latest actions are listed; a battle left open is said so.
	std::string busy;
	for(int i = 0; i < 12; ++i)
		busy += record(i, "INFO", "Report action: turn end");
	busy += record(20, "INFO", "Report action: battle start");
	busy += record(21, "ERROR", "Crash: SIGSEGV (signal 11), address 0x0000000000000010");
	facts = bugReport::readSessionFacts(busy, terms());
	CHECK(facts.actions.size() == bugReport::RECENT_ACTIONS && facts.actions.back() == "22:00:20 battle start");
	CHECK(has(bugReport::contextText(facts), "Battle open: yes\n"));
	CHECK(bugReport::suggestedTitle(facts) == "Crash: segmentation fault after battle start");

	// Nothing known: the plain title. Private text in a value is redacted or dropped.
	CHECK(bugReport::suggestedTitle(bugReport::readSessionFacts("", terms())) == "Unexpected session exit");
	facts = bugReport::readSessionFacts(record(0, "INFO", "Report context: Map: made by alice, 36x36, one level")
		+ record(1, "INFO", "Report context: Note: password = x"), terms());
	CHECK(bugReport::contextText(facts) == "Map: made by <user>, 36x36, one level\n");
	CHECK(bugReport::suggestedTitle(bugReport::readSessionFacts(record(0, "INFO", "Report action: " + std::string(300, 'w')), terms())).size() <= 120);
}

void crashLocationText()
{
	char text[crashLocation::FRAME_TEXT];
	CHECK(std::strcmp(crashLocation::baseName("C:\\Games\\New Horizons\\NH_Client.exe"), "NH_Client.exe") == 0);
	CHECK(std::strcmp(crashLocation::baseName("/usr/lib/libvcmi.so"), "libvcmi.so") == 0);
	CHECK(std::strcmp(crashLocation::baseName("plain"), "plain") == 0);
	CHECK(std::strcmp(crashLocation::baseName(nullptr), "") == 0);
	CHECK(crashLocation::formatFrame(text, sizeof(text), "C:\\Games\\NH\\vcmi.dll", 0x1a2b3c) == std::strlen("vcmi.dll+0x1a2b3c"));
	CHECK(std::string(text) == "vcmi.dll+0x1a2b3c");
	crashLocation::formatFrame(text, sizeof(text), nullptr, 0x7ff612345678ULL);
	CHECK(std::string(text) == "0x00007ff612345678");
	// A module name longer than the buffer is cut, never overrun.
	char small[8];
	CHECK(crashLocation::formatFrame(small, sizeof(small), "longmodulename.dll", 1) == 7);
	CHECK(std::strlen(small) == 7);
	CHECK(crashLocation::formatFrame(text, sizeof(text), (std::string(200, 'm') + ".dll").c_str(), 0x10) < sizeof(text));

	// An address inside this program resolves to a loaded module and an offset.
	static const int anchor = 0;
	crashLocation::describeAddress(&anchor, text, sizeof(text));
	CHECK(has(text, "+0x") && !has(text, "/") && !has(text, "\\"));
	crashLocation::describeAddress(nullptr, text, sizeof(text));
	CHECK(std::string(text) == "0x0000000000000000");
	const void * frames[3] = {&anchor, nullptr, &anchor};
	char stack[crashLocation::STACK_TEXT];
	crashLocation::describeStack(frames, 3, stack, sizeof(stack));
	CHECK(count(stack, " ") == 2 && count(stack, "+0x") == 2 && has(stack, " 0x0000000000000000 "));
}

void filesOnDisk()
{
	const auto root = boost::filesystem::temp_directory_path() / boost::filesystem::unique_path("nh-report-test-%%%%%%%%%%%%%%%%");
	boost::filesystem::create_directories(root / "logs");
	const auto log = root / "client.log";
	{
		boost::filesystem::ofstream out(log, std::ios::binary);
		out << std::string(3 * 1024 * 1024, 'a') << "\n[x] Battle round 6\n";
		boost::filesystem::ofstream previous(root / "client.previous.log", std::ios::binary);
		previous << "[x] Earlier segment\n";
	}
	// Both retained segments form the session; an unreadably long record is removed.
	const auto raw = bugReport::readSessionLog(log);
	CHECK(raw.rfind("[x] Earlier segment\n", 0) == 0 && raw.size() > 3 * 1024 * 1024);
	const auto selected = bugReport::readSanitizedLog(log);
	CHECK(selected.size() < 1024);
	CHECK(has(selected, "Earlier segment") && has(selected, "Battle round 6") && has(selected, bugReport::REMOVED_RECORD));
	{
		boost::filesystem::ofstream out(root / "big.txt", std::ios::binary);
		for(int i = 0; i < 70000; ++i)
			out << "[x] DEBUG line " << i << " " << std::string(60, 'p') << '\n';
	}
	// An ordinary log over 4 MiB is read from a whole line near its end.
	const auto big = bugReport::readSessionLog(root / "big.txt");
	CHECK(big.size() <= 4 * 1024 * 1024 && big.rfind("[x] DEBUG line ", 0) == 0 && has(big, "line 69999 "));
	CHECK(bugReport::readSanitizedLog(root / "big.txt").size() <= bugReport::LOG_BUDGET_BYTES);

	// Dump and save are found only where the game puts them.
	bugReport::SessionFacts facts;
	facts.loadedSave = "Saves/All for One 2026-12-11 2/Quicksave";
	auto found = bugReport::findAttachments(root / "logs", root / "MySaves", facts, 0);
	CHECK(found.crashDump.empty() && found.save.empty() && bugReport::attachmentText(found).empty());
	boost::filesystem::create_directories(root / "MySaves" / "All for One 2026-12-11 2");
	found = bugReport::findAttachments(root / "logs", root / "MySaves", facts, 0);
	CHECK(found.save == root / "MySaves" / "All for One 2026-12-11 2");
	{
		boost::filesystem::ofstream save(root / "MySaves" / "All for One 2026-12-11 2" / "Quicksave.vsgm1");
		save << "x";
		boost::filesystem::ofstream dump(root / "logs" / "NH_Client.exe_crashinfo.dmp");
		dump << "x";
		boost::filesystem::ofstream empty(root / "logs" / "Other_crashinfo.dmp");
		boost::filesystem::ofstream other(root / "logs" / "notes.dmp");
		other << "x";
	}
	found = bugReport::findAttachments(root / "logs", root / "MySaves", facts, 0);
	CHECK(found.crashDump == root / "logs" / "NH_Client.exe_crashinfo.dmp");
	CHECK(found.save == root / "MySaves" / "All for One 2026-12-11 2" / "Quicksave.vsgm1");
	const auto text = bugReport::attachmentText(found);
	CHECK(has(text, "NH_Client.exe_crashinfo.dmp") && has(text, "Quicksave.vsgm1") && has(text, "Nothing is uploaded"));
	CHECK(has(text, root.string()) && has(text, "drag the crash dump") && has(text, "ZIP"));
	// Under the home directory the account is not spelled out.
	bugReport::Attachments home;
	home.save = boost::filesystem::path("/home/alice/.local/share/new-horizons/Saves/Game 1/Quicksave.vsgm1");
	const auto homeText = bugReport::attachmentText(home, "/home/alice");
	CHECK(has(homeText, "\n~/.local/share/new-horizons/Saves/Game 1/Quicksave.vsgm1\n") && !has(homeText, "alice"));
	CHECK(!has(homeText, "crash dump") && has(homeText, "ZIP"));
	home.save = boost::filesystem::path("/home/alicia/Saves/x.vsgm1");
	CHECK(has(bugReport::attachmentText(home, "/home/alice"), "/home/alicia/Saves/x.vsgm1"));
	// A dump older than the session belongs to an earlier crash.
	const auto written = static_cast<std::int64_t>(boost::filesystem::last_write_time(root / "logs" / "NH_Client.exe_crashinfo.dmp"));
	CHECK(bugReport::findAttachments(root / "logs", root / "MySaves", facts, written + 60).crashDump.empty());
	CHECK(!bugReport::findAttachments(root / "logs", root / "MySaves", facts, written).crashDump.empty());
	// A save name that is not the game's own is never followed.
	facts.loadedSave = "../Saves/All for One 2026-12-11 2/Quicksave";
	CHECK(bugReport::findAttachments(root / "logs", root / "MySaves", facts, 0).save.empty());
	facts.loadedSave = "Maps/All for One";
	CHECK(bugReport::findAttachments(root / "logs", root / "MySaves", facts, 0).save.empty());
	facts.loadedSave = "<path>/Quicksave";
	CHECK(bugReport::findAttachments(root / "logs", root / "MySaves", facts, 0).save.empty());

	const auto destination = root / "reviewed";
	CHECK(bugReport::saveReviewedLog(destination, "reviewed text"));
	CHECK(!bugReport::saveReviewedLog(destination, "overwrite"));
	boost::filesystem::ifstream input(destination / "reviewed-report.txt");
	std::string line;
	std::getline(input, line);
	CHECK(line == "reviewed text");
	input.close();
	boost::filesystem::remove_all(root);
}
}

int main()
{
	try
	{
		diagnosticRecordsSurvive();
		pathsLoseOnlyTheirPrivatePart();
		sensitiveFragmentsAreRedacted();
		sensitiveRecordsAreRemoved();
		selectionKeepsWhatDiagnoses();
		factsAndTitle();
		crashLocationText();
		filesOnDisk();
		std::cout << "Bug report data checks passed\n";
		return 0;
	}
	catch(const std::exception & error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
