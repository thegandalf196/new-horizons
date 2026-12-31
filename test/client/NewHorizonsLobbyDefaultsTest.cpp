/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include <functional>
#include "../../client/lobby/NewGameMode.h"
#include "../../client/lobby/NewHorizonsLobbyDefaults.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/json/JsonUtils.h"

namespace
{
newHorizonsLobbyDefaults::Values lobbyDefaultsTestValues()
{
	newHorizonsLobbyDefaults::Values values;
	values.leadershipMode = LeadershipMode::SOFT;
	values.neutralArmySizePercent = 60;
	values.recruitmentGrowthPercent = 75;
	values.governors = false;
	values.daysMarch = false;
	values.caravans = false;
	values.fogOfWar = !ExtraOptionsInfo::FOG_OF_WAR_DEFAULT;
	values.unlimitedReplay = true;
	return values;
}

constexpr auto ALONE = newHorizonsLobbyDefaults::Company::ALONE;
constexpr auto OTHER_PEOPLE = newHorizonsLobbyDefaults::Company::OTHER_PEOPLE;

JsonNode writeAlone(const newHorizonsLobbyDefaults::Values & values)
{
	return newHorizonsLobbyDefaults::write(values, ALONE, JsonNode());
}

std::optional<newHorizonsLobbyDefaults::Values> readAlone(const JsonNode & stored)
{
	return newHorizonsLobbyDefaults::read(stored, ALONE);
}
}

TEST(NewHorizonsLobbyDefaults, StoredDefaultsAreRequestedOnceWhenTheLobbyOpens)
{
	const auto stored = readAlone(writeAlone(lobbyDefaultsTestValues()));
	ASSERT_TRUE(stored);
	EXPECT_EQ(*stored, lobbyDefaultsTestValues());

	ExtraOptionsInfo lobby;
	lobby.cheatsAllowed = false;
	newHorizonsLobbyDefaults::LobbySession session;
	const auto opened = session.update(lobby, stored);
	ASSERT_TRUE(opened.request);
	EXPECT_FALSE(opened.store);
	EXPECT_EQ(opened.request->leadershipMode, LeadershipMode::SOFT);
	EXPECT_EQ(opened.request->neutralArmySizePercent, 60);
	EXPECT_EQ(opened.request->recruitmentGrowthPercent, 75);
	EXPECT_EQ(opened.request->governors, false);
	EXPECT_EQ(opened.request->daysMarch, false);
	EXPECT_EQ(opened.request->caravans, false);
	EXPECT_EQ(opened.request->fogOfWar, !ExtraOptionsInfo::FOG_OF_WAR_DEFAULT);
	// Extra Options belong to the same default.
	EXPECT_TRUE(opened.request->cheatsAllowed);
	EXPECT_TRUE(opened.request->unlimitedReplay);
	EXPECT_FALSE(opened.request->recordGame);

	// The host admitted the request: nothing more to send or to store.
	const auto admitted = session.update(*opened.request, stored);
	EXPECT_FALSE(admitted.request);
	EXPECT_FALSE(admitted.store);
}

TEST(NewHorizonsLobbyDefaults, OnlyATournamentLobbyOpensWithAMatch)
{
	newHorizonsLobbyDefaults::LobbySession tournamentLobby(openingTournament(NewGameMode::TOURNAMENT));
	const auto opened = tournamentLobby.update(ExtraOptionsInfo(), std::nullopt);
	ASSERT_TRUE(opened.request && opened.request->tournament);
	EXPECT_EQ(opened.request->tournament->days, (std::vector<int32_t>{14, 28, 42}));
	EXPECT_FALSE(opened.request->tournament->rival);
	EXPECT_EQ(newHorizonsLobbyDefaults::capture(*opened.request), newHorizonsLobbyDefaults::Values());

	// The player's own schedule is never replaced by the opening one.
	auto lobby = *opened.request;
	lobby.tournament->setFights(5);
	EXPECT_FALSE(tournamentLobby.update(lobby, std::nullopt).request);

	for(const auto mode : {NewGameMode::CLASSIC, NewGameMode::BATTLE})
	{
		newHorizonsLobbyDefaults::LobbySession session(openingTournament(mode));
		EXPECT_FALSE(session.update(ExtraOptionsInfo(), std::nullopt).request);
		const auto withDefaults = newHorizonsLobbyDefaults::LobbySession(openingTournament(mode)).update(ExtraOptionsInfo(), lobbyDefaultsTestValues());
		ASSERT_TRUE(withDefaults.request);
		EXPECT_FALSE(withDefaults.request->tournament);
	}
}

TEST(NewHorizonsLobbyDefaults, ATournamentLobbyRequestsTheStoredDefaultTogetherWithTheMatch)
{
	const std::optional stored(lobbyDefaultsTestValues());
	newHorizonsLobbyDefaults::LobbySession session(openingTournament(NewGameMode::TOURNAMENT));
	const auto opened = session.update(ExtraOptionsInfo(), stored);
	ASSERT_TRUE(opened.request);
	EXPECT_TRUE(opened.request->tournament);
	EXPECT_EQ(newHorizonsLobbyDefaults::capture(*opened.request), *stored);
	const auto admitted = session.update(*opened.request, stored);
	EXPECT_FALSE(admitted.request);
	EXPECT_FALSE(admitted.store);
}

TEST(NewHorizonsLobbyDefaults, WaitingForTheHostNeverOverwritesTheStoredDefault)
{
	const std::optional stored(lobbyDefaultsTestValues());
	const ExtraOptionsInfo builtIn{};
	newHorizonsLobbyDefaults::LobbySession session;
	ASSERT_TRUE(session.update(builtIn, stored).request);

	// Another lobby update arrives before the host answers the request.
	const auto waiting = session.update(builtIn, stored);
	EXPECT_FALSE(waiting.request);
	EXPECT_FALSE(waiting.store);
}

TEST(NewHorizonsLobbyDefaults, LaterChangesBecomeTheStoredDefault)
{
	const std::optional stored(lobbyDefaultsTestValues());
	newHorizonsLobbyDefaults::LobbySession session;
	auto lobby = *session.update(ExtraOptionsInfo(), stored).request;
	session.update(lobby, stored);

	lobby.leadershipMode = LeadershipMode::NO;
	lobby.neutralArmySizePercent = 35;
	lobby.recruitmentGrowthPercent = 100;
	const auto changed = session.update(lobby, stored);
	EXPECT_FALSE(changed.request);
	ASSERT_TRUE(changed.store);
	auto expected = lobbyDefaultsTestValues();
	expected.leadershipMode = LeadershipMode::NO;
	expected.neutralArmySizePercent = 35;
	expected.recruitmentGrowthPercent = 100;
	EXPECT_EQ(*changed.store, expected);

	// What is stored reads back as the same options, so the next update is quiet.
	const auto reread = readAlone(writeAlone(*changed.store));
	const auto quiet = session.update(lobby, reread);
	EXPECT_FALSE(quiet.request);
	EXPECT_FALSE(quiet.store);
}

TEST(NewHorizonsLobbyDefaults, ADefaultCheckedInTheLobbyFollowsLaterChanges)
{
	newHorizonsLobbyDefaults::LobbySession session;
	ExtraOptionsInfo lobby;
	EXPECT_FALSE(session.update(lobby, std::nullopt).request);

	// The player checks "Use as default": the tab stores the options shown.
	const std::optional stored(newHorizonsLobbyDefaults::capture(lobby));
	lobby.caravans = false;
	const auto changed = session.update(lobby, stored);
	EXPECT_FALSE(changed.request);
	ASSERT_TRUE(changed.store);
	EXPECT_FALSE(changed.store->caravans);
}

TEST(NewHorizonsLobbyDefaults, InvalidStoredValuesFallBackPerOption)
{
	const newHorizonsLobbyDefaults::Values builtIn{};

	JsonNode unknownMode = writeAlone(lobbyDefaultsTestValues());
	unknownMode["leadershipMode"].String() = "strict";
	auto values = readAlone(unknownMode);
	ASSERT_TRUE(values);
	auto expected = lobbyDefaultsTestValues();
	expected.leadershipMode = builtIn.leadershipMode;
	EXPECT_EQ(*values, expected);

	for(const double percent : {-5.0, 101.0, 1000000000000.0, 60.5})
	{
		JsonNode outOfRange = writeAlone(lobbyDefaultsTestValues());
		outOfRange["neutralArmySizePercent"].Float() = percent;
		values = readAlone(outOfRange);
		ASSERT_TRUE(values);
		expected = lobbyDefaultsTestValues();
		expected.neutralArmySizePercent = newHorizonsLobbyDefaults::NEUTRAL_ARMY_MAP_DEFAULT;
		EXPECT_EQ(*values, expected) << percent;
	}

	JsonNode mistyped = writeAlone(lobbyDefaultsTestValues());
	mistyped["leadershipMode"].Integer() = 2;
	mistyped["neutralArmySizePercent"].String() = "60";
	mistyped["recruitmentGrowthPercent"].String() = "75";
	mistyped["governors"].String() = "off";
	mistyped["daysMarch"].Integer() = 0;
	mistyped["caravans"].Struct();
	mistyped["fogOfWar"].Integer() = 1;
	mistyped["extraOptions"]["singlePlayer"]["unlimitedReplay"].String() = "yes";
	values = readAlone(mistyped);
	ASSERT_TRUE(values);
	EXPECT_EQ(*values, builtIn);

	JsonNode missing;
	missing["enabled"].Bool() = true;
	missing["caravans"].Bool() = false;
	values = readAlone(missing);
	ASSERT_TRUE(values);
	expected = builtIn;
	expected.caravans = false;
	EXPECT_EQ(*values, expected);
}

TEST(NewHorizonsLobbyDefaults, RecruitmentGrowthRemembersAnExplicitHalfAndKeepsOlderDefaultsImplicit)
{
	for(const int percent : {50, 75, 100})
	{
		auto desired = lobbyDefaultsTestValues();
		desired.recruitmentGrowthPercent = percent;
		const auto stored = readAlone(writeAlone(desired));
		ASSERT_EQ(stored, desired);
		newHorizonsLobbyDefaults::LobbySession session;
		const auto first = session.update(ExtraOptionsInfo{}, stored);
		ASSERT_TRUE(first.request);
		EXPECT_EQ(first.request->recruitmentGrowthPercent, percent);
		EXPECT_FALSE(session.update(*first.request, stored).request);
	}

	auto expected = lobbyDefaultsTestValues();
	expected.recruitmentGrowthPercent.reset();
	JsonNode node = writeAlone(expected);
	node.Struct().erase("recruitmentGrowthPercent");
	EXPECT_EQ(readAlone(node), expected);
	for(double invalid : {-1.0, 0.0, 49.0, 50.1, 74.5, 99.0, 101.0, 1e100})
	{
		node["recruitmentGrowthPercent"].Float() = invalid;
		EXPECT_EQ(readAlone(node), expected) << invalid;
	}
}

TEST(NewHorizonsLobbyDefaults, UncheckingClearsTheStoredDefault)
{
	const JsonNode cleared = newHorizonsLobbyDefaults::cleared();
	EXPECT_FALSE(readAlone(cleared));
	EXPECT_EQ(cleared["leadershipMode"].String(), "hard");
	EXPECT_EQ(cleared["neutralArmySizePercent"].Integer(), 0);
	EXPECT_EQ(cleared["recruitmentGrowthPercent"].Integer(), 0);
	EXPECT_TRUE(cleared["governors"].Bool());
	EXPECT_TRUE(cleared["daysMarch"].Bool());
	EXPECT_TRUE(cleared["caravans"].Bool());
	EXPECT_EQ(cleared["fogOfWar"].Bool(), ExtraOptionsInfo::FOG_OF_WAR_DEFAULT);

	// With nothing stored the next lobby keeps the built-in options and stores nothing.
	newHorizonsLobbyDefaults::LobbySession session;
	ExtraOptionsInfo lobby;
	const auto opened = session.update(lobby, readAlone(cleared));
	EXPECT_FALSE(opened.request);
	EXPECT_FALSE(opened.store);
	lobby.leadershipMode = LeadershipMode::SOFT;
	const auto changed = session.update(lobby, readAlone(cleared));
	EXPECT_FALSE(changed.request);
	EXPECT_FALSE(changed.store);
}

TEST(NewHorizonsLobbyDefaults, NothingIsStoredWithoutAnEnabledNode)
{
	EXPECT_FALSE(readAlone(JsonNode()));
	EXPECT_FALSE(readAlone(JsonNode("soft")));
	JsonNode mistyped = writeAlone(lobbyDefaultsTestValues());
	mistyped["enabled"].String() = "yes";
	EXPECT_FALSE(readAlone(mistyped));
}

TEST(NewHorizonsLobbyDefaults, BuiltInOptionsNeverBecomeExplicitRequests)
{
	// A stored default equal to the built-in options leaves a fresh lobby untouched.
	newHorizonsLobbyDefaults::LobbySession session;
	const auto opened = session.update(ExtraOptionsInfo(), newHorizonsLobbyDefaults::Values());
	EXPECT_FALSE(opened.request);
	EXPECT_FALSE(opened.store);

	// Only the option that differs is requested; "on" stays the map/installed rule.
	auto values = newHorizonsLobbyDefaults::Values();
	values.daysMarch = false;
	ExtraOptionsInfo info;
	newHorizonsLobbyDefaults::apply(values, info);
	EXPECT_EQ(info.daysMarch, false);
	EXPECT_FALSE(info.leadershipMode);
	EXPECT_FALSE(info.neutralArmySizePercent);
	EXPECT_FALSE(info.governors);
	EXPECT_FALSE(info.caravans);

	// Returning to the map/default neutral size removes the explicit percentage.
	info.neutralArmySizePercent = 40;
	newHorizonsLobbyDefaults::apply(values, info);
	EXPECT_FALSE(info.neutralArmySizePercent);
	EXPECT_EQ(newHorizonsLobbyDefaults::capture(info), values);
}

TEST(NewHorizonsLobbyDefaults, SettingsSchemaDeclaresEveryStoredOptionWithItsBuiltInValue)
{
	const JsonNode schema(JsonPath::builtin("config/schemas/settings.json"));
	const JsonNode & declared = schema["properties"]["newHorizons"]["properties"]["lobbyDefaults"];
	const JsonNode cleared = newHorizonsLobbyDefaults::cleared();
	std::set<std::string> required;
	for(const auto & name : declared["required"].Vector())
		required.insert(name.String());
	// Fog of War is newer than the stored defaults of some players. A default here would
	// be read as their choice, so it is left out and the built-in one applies.
	EXPECT_TRUE(declared["properties"]["fogOfWar"].isStruct());
	EXPECT_TRUE(declared["properties"]["fogOfWar"]["default"].isNull());
	EXPECT_EQ(required.size() + 1, cleared.Struct().size());
	// So are the pages that joined the default later.
	for(const auto * page : {"extraOptions", "turnTimers"})
	{
		EXPECT_TRUE(declared["properties"][page].isStruct()) << page;
		EXPECT_TRUE(declared["properties"][page]["default"].isNull()) << page;
	}
	for(const auto & [name, value] : cleared.Struct())
	{
		if(name == "fogOfWar")
			continue;
		EXPECT_TRUE(required.count(name)) << name;
		EXPECT_EQ(declared["properties"][name]["default"], value) << name;
	}
}

TEST(NewHorizonsLobbyDefaults, RestoringDefaultsDropsEveryRequestOnAllPages)
{
	ExtraOptionsInfo lobby;
	lobby.cheatsAllowed = false;
	EXPECT_FALSE(newHorizonsLobbyDefaults::isBuiltIn(lobby, ALONE));
	EXPECT_TRUE(newHorizonsLobbyDefaults::isBuiltIn(lobby, OTHER_PEOPLE)) << "cheats start forbidden with other people";
	lobby.recordGame = true;
	newHorizonsLobbyDefaults::apply(lobbyDefaultsTestValues(), lobby);
	ASSERT_FALSE(newHorizonsLobbyDefaults::isBuiltIn(lobby, ALONE));

	newHorizonsLobbyDefaults::restoreBuiltIn(lobby, ALONE);
	// The single source: what the lobby reads after restoring is the built-in Values{}.
	EXPECT_EQ(newHorizonsLobbyDefaults::capture(lobby), newHorizonsLobbyDefaults::Values());
	EXPECT_TRUE(newHorizonsLobbyDefaults::isBuiltIn(lobby, ALONE));
	EXPECT_EQ(lobby.requestedLeadershipMode(), LeadershipMode::HARD) << "Hard is the default";
	// No explicit request survives, so a map's own rule applies again.
	EXPECT_FALSE(lobby.leadershipMode || lobby.neutralArmySizePercent || lobby.recruitmentGrowthPercent
		|| lobby.governors || lobby.daysMarch || lobby.caravans || lobby.fogOfWar);
	EXPECT_TRUE(lobby.cheatsAllowed);
	EXPECT_FALSE(lobby.unlimitedReplay || lobby.recordGame);

	// The tournament belongs to the mode chosen in the main menu.
	lobby.tournament = tournament::Request::withDefaults();
	EXPECT_TRUE(newHorizonsLobbyDefaults::isBuiltIn(lobby, ALONE));
	newHorizonsLobbyDefaults::restoreBuiltIn(lobby, ALONE);
	EXPECT_TRUE(lobby.tournament);

	// Explicit requests that equal the defaults read as built-in too: nothing to restore.
	ExtraOptionsInfo explicitDefaults;
	explicitDefaults.leadershipMode = LeadershipMode::HARD;
	explicitDefaults.daysMarch = true;
	EXPECT_TRUE(newHorizonsLobbyDefaults::isBuiltIn(explicitDefaults, ALONE));
}

TEST(NewHorizonsLobbyDefaults, ExtraOptionsAreKeptApartForGamesAloneAndWithOtherPeople)
{
	auto alone = lobbyDefaultsTestValues();
	alone.cheatsAllowed = false;
	const JsonNode node = writeAlone(alone);
	auto together = *newHorizonsLobbyDefaults::read(node, OTHER_PEOPLE);
	EXPECT_EQ(together.leadershipMode, alone.leadershipMode) << "match rules are the same for both";
	EXPECT_FALSE(together.cheatsAllowed || together.unlimitedReplay || together.recordGame);

	together.recordGame = true;
	const JsonNode both = newHorizonsLobbyDefaults::write(together, OTHER_PEOPLE, node);
	EXPECT_EQ(readAlone(both), alone);
	EXPECT_EQ(newHorizonsLobbyDefaults::read(both, OTHER_PEOPLE), together);
}

TEST(NewHorizonsLobbyDefaults, TurnTimersAreStoredBesideTheOtherPages)
{
	EXPECT_FALSE(newHorizonsLobbyDefaults::readTimers(newHorizonsLobbyDefaults::cleared()));
	const JsonNode withoutTimers = writeAlone(lobbyDefaultsTestValues());
	EXPECT_TRUE(newHorizonsLobbyDefaults::readTimers(withoutTimers) == TurnTimerInfo());

	TurnTimerInfo timers;
	timers.baseTimer = 480000;
	timers.turnTimer = 240000;
	timers.battleTimer = 60000;
	timers.unitTimer = 15000;
	timers.accumulatingTurnTimer = true;
	const JsonNode node = newHorizonsLobbyDefaults::writeTimers(timers, withoutTimers);
	EXPECT_TRUE(newHorizonsLobbyDefaults::readTimers(node) == timers);
	EXPECT_EQ(readAlone(node), lobbyDefaultsTestValues());
	// A later change of a match rule keeps the timers.
	EXPECT_TRUE(newHorizonsLobbyDefaults::readTimers(newHorizonsLobbyDefaults::write(newHorizonsLobbyDefaults::Values(), ALONE, node)) == timers);

	JsonNode broken = node;
	broken["turnTimers"]["base"].Float() = 1e18;
	broken["turnTimers"]["turn"].Integer() = -5;
	broken["turnTimers"]["battle"].String() = "60000";
	const auto read = newHorizonsLobbyDefaults::readTimers(broken);
	ASSERT_TRUE(read);
	EXPECT_EQ(read->baseTimer + read->turnTimer + read->battleTimer, 0);
	EXPECT_EQ(read->unitTimer, timers.unitTimer);
}

TEST(NewHorizonsLobbyDefaults, TurnTimersAreRequestedOnceAndThenFollowTheLobby)
{
	TurnTimerInfo stored;
	stored.turnTimer = 240000;
	newHorizonsLobbyDefaults::TimerSession session;
	const auto opened = session.update(TurnTimerInfo(), stored);
	ASSERT_TRUE(opened.request);
	EXPECT_TRUE(*opened.request == stored);
	const auto waiting = session.update(TurnTimerInfo(), stored);
	EXPECT_FALSE(waiting.request || waiting.store) << "the host has not answered yet";
	const auto admitted = session.update(stored, stored);
	EXPECT_FALSE(admitted.request || admitted.store);

	TurnTimerInfo changed = stored;
	changed.unitTimer = 15000;
	const auto step = session.update(changed, stored);
	ASSERT_TRUE(step.store);
	EXPECT_TRUE(*step.store == changed);
	EXPECT_FALSE(session.update(changed, std::nullopt).store) << "nothing is stored without a default";
}

TEST(NewHorizonsLobbyDefaults, RememberedExtraOptionsMoveToTheDefaultOnce)
{
	using newHorizonsLobbyDefaults::withRememberedExtraOptions;
	// One person's cheats were noted the other way round.
	JsonNode remembered;
	remembered["singlePlayer"]["cheatsNotAllowed"].Bool() = true;
	remembered["singlePlayer"]["recordGame"].Bool() = true;
	remembered["multiPlayer"]["cheatsAllowed"].Bool() = true;

	const auto fresh = withRememberedExtraOptions(newHorizonsLobbyDefaults::cleared(), remembered);
	ASSERT_TRUE(fresh);
	auto alone = newHorizonsLobbyDefaults::builtIn(ALONE);
	alone.cheatsAllowed = false;
	alone.recordGame = true;
	EXPECT_EQ(readAlone(*fresh), alone);
	auto together = newHorizonsLobbyDefaults::builtIn(OTHER_PEOPLE);
	together.cheatsAllowed = true;
	EXPECT_EQ(newHorizonsLobbyDefaults::read(*fresh, OTHER_PEOPLE), together);
	EXPECT_FALSE(withRememberedExtraOptions(*fresh, remembered)) << "the new place holds the newer choice";

	// A default kept by an earlier version has only the NH Options, and keeps them.
	JsonNode earlier = writeAlone(lobbyDefaultsTestValues());
	earlier.Struct().erase("extraOptions");
	const auto joined = withRememberedExtraOptions(earlier, remembered);
	ASSERT_TRUE(joined);
	auto expected = lobbyDefaultsTestValues();
	expected.cheatsAllowed = false;
	expected.unlimitedReplay = false;
	expected.recordGame = true;
	EXPECT_EQ(readAlone(*joined), expected);
}

TEST(NewHorizonsLobbyDefaults, RememberedBuiltInExtraOptionsTurnNoDefaultOn)
{
	JsonNode remembered;
	remembered["singlePlayer"]["cheatsNotAllowed"].Bool() = false;
	remembered["multiPlayer"]["unlimitedReplay"].Bool() = false;
	EXPECT_FALSE(newHorizonsLobbyDefaults::withRememberedExtraOptions(newHorizonsLobbyDefaults::cleared(), remembered));
	EXPECT_FALSE(newHorizonsLobbyDefaults::withRememberedExtraOptions(JsonNode(), JsonNode()));
}

namespace
{
/// The stored default after the game saved its settings file and started again.
JsonNode afterARestart(const JsonNode & stored)
{
	JsonNode config;
	JsonUtils::maximize(config, "vcmi:settings");
	config["newHorizons"]["lobbyDefaults"] = stored;
	JsonUtils::minimize(config, "vcmi:settings");
	const auto text = config.toString();
	JsonNode reloaded(text.data(), text.size(), "Settings after a restart");
	JsonUtils::maximize(reloaded, "vcmi:settings");
	return reloaded["newHorizons"]["lobbyDefaults"];
}
}

TEST(NewHorizonsLobbyDefaults, TheOptionsOfAllThreePagesSurviveARestart)
{
	TurnTimerInfo timers;
	timers.baseTimer = 480000;
	timers.turnTimer = 240000;
	timers.battleTimer = 60000;
	timers.unitTimer = 15000;
	timers.accumulatingTurnTimer = true;
	timers.accumulatingUnitTimer = true;
	const auto alone = lobbyDefaultsTestValues();
	auto together = alone;
	together.cheatsAllowed = true;
	together.unlimitedReplay = false;
	together.recordGame = true;
	const JsonNode stored = newHorizonsLobbyDefaults::writeTimers(timers,
		newHorizonsLobbyDefaults::write(together, OTHER_PEOPLE, writeAlone(alone)));

	const JsonNode loaded = afterARestart(stored);
	EXPECT_EQ(readAlone(loaded), alone);
	EXPECT_EQ(newHorizonsLobbyDefaults::read(loaded, OTHER_PEOPLE), together);
	EXPECT_TRUE(newHorizonsLobbyDefaults::readTimers(loaded) == timers);
}

TEST(NewHorizonsLobbyDefaults, EachOptionSurvivesARestartOnItsOwn)
{
	using Values = newHorizonsLobbyDefaults::Values;
	const auto changed = lobbyDefaultsTestValues();
	const std::vector<std::function<void(Values &)>> choices = {
		[&](Values & values) { values.leadershipMode = changed.leadershipMode; },
		[&](Values & values) { values.neutralArmySizePercent = changed.neutralArmySizePercent; },
		[&](Values & values) { values.recruitmentGrowthPercent = changed.recruitmentGrowthPercent; },
		[&](Values & values) { values.governors = changed.governors; },
		[&](Values & values) { values.daysMarch = changed.daysMarch; },
		[&](Values & values) { values.caravans = changed.caravans; },
		[&](Values & values) { values.fogOfWar = changed.fogOfWar; },
		[](Values & values) { values.cheatsAllowed = !values.cheatsAllowed; },
		[](Values & values) { values.unlimitedReplay = !values.unlimitedReplay; },
		[](Values & values) { values.recordGame = !values.recordGame; }
	};
	for(size_t index = 0; index < choices.size(); ++index)
	{
		SCOPED_TRACE(index);
		auto values = newHorizonsLobbyDefaults::builtIn(ALONE);
		choices[index](values);
		ASSERT_FALSE(values == newHorizonsLobbyDefaults::builtIn(ALONE));
		EXPECT_EQ(readAlone(afterARestart(writeAlone(values))), values);
	}
}

TEST(NewHorizonsLobbyDefaults, AFileThatLostTheLaterPagesReadsThemAsBuiltIn)
{
	// What earlier versions left of a default with all three pages.
	JsonNode stored;
	stored["enabled"].Bool() = true;
	stored["leadershipMode"].String() = "soft";
	const JsonNode loaded = afterARestart(stored);
	auto expected = newHorizonsLobbyDefaults::builtIn(ALONE);
	expected.leadershipMode = LeadershipMode::SOFT;
	EXPECT_EQ(readAlone(loaded), expected);
	EXPECT_TRUE(newHorizonsLobbyDefaults::readTimers(loaded) == TurnTimerInfo());
}
