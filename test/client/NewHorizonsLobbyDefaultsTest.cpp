/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/lobby/NewGameMode.h"
#include "../../client/lobby/NewHorizonsLobbyDefaults.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/json/JsonNode.h"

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
	return values;
}
}

TEST(NewHorizonsLobbyDefaults, StoredDefaultsAreRequestedOnceWhenTheLobbyOpens)
{
	const auto stored = newHorizonsLobbyDefaults::read(newHorizonsLobbyDefaults::write(lobbyDefaultsTestValues()));
	ASSERT_TRUE(stored);
	EXPECT_EQ(*stored, lobbyDefaultsTestValues());

	ExtraOptionsInfo lobby;
	lobby.cheatsAllowed = false;
	lobby.unlimitedReplay = true;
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
	// Options of other tabs travel in the same request and must stay as they are.
	EXPECT_FALSE(opened.request->cheatsAllowed);
	EXPECT_TRUE(opened.request->unlimitedReplay);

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
	const auto reread = newHorizonsLobbyDefaults::read(newHorizonsLobbyDefaults::write(*changed.store));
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

	JsonNode unknownMode = newHorizonsLobbyDefaults::write(lobbyDefaultsTestValues());
	unknownMode["leadershipMode"].String() = "strict";
	auto values = newHorizonsLobbyDefaults::read(unknownMode);
	ASSERT_TRUE(values);
	auto expected = lobbyDefaultsTestValues();
	expected.leadershipMode = builtIn.leadershipMode;
	EXPECT_EQ(*values, expected);

	for(const double percent : {-5.0, 101.0, 1000000000000.0, 60.5})
	{
		JsonNode outOfRange = newHorizonsLobbyDefaults::write(lobbyDefaultsTestValues());
		outOfRange["neutralArmySizePercent"].Float() = percent;
		values = newHorizonsLobbyDefaults::read(outOfRange);
		ASSERT_TRUE(values);
		expected = lobbyDefaultsTestValues();
		expected.neutralArmySizePercent = newHorizonsLobbyDefaults::NEUTRAL_ARMY_MAP_DEFAULT;
		EXPECT_EQ(*values, expected) << percent;
	}

	JsonNode mistyped = newHorizonsLobbyDefaults::write(lobbyDefaultsTestValues());
	mistyped["leadershipMode"].Integer() = 2;
	mistyped["neutralArmySizePercent"].String() = "60";
	mistyped["recruitmentGrowthPercent"].String() = "75";
	mistyped["governors"].String() = "off";
	mistyped["daysMarch"].Integer() = 0;
	mistyped["caravans"].Struct();
	mistyped["fogOfWar"].Integer() = 1;
	values = newHorizonsLobbyDefaults::read(mistyped);
	ASSERT_TRUE(values);
	EXPECT_EQ(*values, builtIn);

	JsonNode missing;
	missing["enabled"].Bool() = true;
	missing["caravans"].Bool() = false;
	values = newHorizonsLobbyDefaults::read(missing);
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
		const auto stored = newHorizonsLobbyDefaults::read(newHorizonsLobbyDefaults::write(desired));
		ASSERT_EQ(stored, desired);
		newHorizonsLobbyDefaults::LobbySession session;
		const auto first = session.update(ExtraOptionsInfo{}, stored);
		ASSERT_TRUE(first.request);
		EXPECT_EQ(first.request->recruitmentGrowthPercent, percent);
		EXPECT_FALSE(session.update(*first.request, stored).request);
	}

	auto expected = lobbyDefaultsTestValues();
	expected.recruitmentGrowthPercent.reset();
	JsonNode node = newHorizonsLobbyDefaults::write(expected);
	node.Struct().erase("recruitmentGrowthPercent");
	EXPECT_EQ(newHorizonsLobbyDefaults::read(node), expected);
	for(double invalid : {-1.0, 0.0, 49.0, 50.1, 74.5, 99.0, 101.0, 1e100})
	{
		node["recruitmentGrowthPercent"].Float() = invalid;
		EXPECT_EQ(newHorizonsLobbyDefaults::read(node), expected) << invalid;
	}
}

TEST(NewHorizonsLobbyDefaults, UncheckingClearsTheStoredDefault)
{
	const JsonNode cleared = newHorizonsLobbyDefaults::cleared();
	EXPECT_FALSE(newHorizonsLobbyDefaults::read(cleared));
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
	const auto opened = session.update(lobby, newHorizonsLobbyDefaults::read(cleared));
	EXPECT_FALSE(opened.request);
	EXPECT_FALSE(opened.store);
	lobby.leadershipMode = LeadershipMode::SOFT;
	const auto changed = session.update(lobby, newHorizonsLobbyDefaults::read(cleared));
	EXPECT_FALSE(changed.request);
	EXPECT_FALSE(changed.store);
}

TEST(NewHorizonsLobbyDefaults, NothingIsStoredWithoutAnEnabledNode)
{
	EXPECT_FALSE(newHorizonsLobbyDefaults::read(JsonNode()));
	EXPECT_FALSE(newHorizonsLobbyDefaults::read(JsonNode("soft")));
	JsonNode mistyped = newHorizonsLobbyDefaults::write(lobbyDefaultsTestValues());
	mistyped["enabled"].String() = "yes";
	EXPECT_FALSE(newHorizonsLobbyDefaults::read(mistyped));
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
	for(const auto & [name, value] : cleared.Struct())
	{
		if(name == "fogOfWar")
			continue;
		EXPECT_TRUE(required.count(name)) << name;
		EXPECT_EQ(declared["properties"][name]["default"], value) << name;
	}
}

TEST(NewHorizonsLobbyDefaults, RestoringDefaultsDropsEveryRequestAndKeepsOtherTabs)
{
	ExtraOptionsInfo lobby;
	lobby.cheatsAllowed = false;
	lobby.unlimitedReplay = true;
	EXPECT_TRUE(newHorizonsLobbyDefaults::isBuiltIn(lobby));
	newHorizonsLobbyDefaults::apply(lobbyDefaultsTestValues(), lobby);
	ASSERT_FALSE(newHorizonsLobbyDefaults::isBuiltIn(lobby));

	newHorizonsLobbyDefaults::restoreBuiltIn(lobby);
	// The single source: what the lobby reads after restoring is the built-in Values{}.
	EXPECT_EQ(newHorizonsLobbyDefaults::capture(lobby), newHorizonsLobbyDefaults::Values());
	EXPECT_TRUE(newHorizonsLobbyDefaults::isBuiltIn(lobby));
	EXPECT_EQ(lobby.requestedLeadershipMode(), LeadershipMode::HARD) << "Hard is the default";
	// No explicit request survives, so a map's own rule applies again.
	EXPECT_FALSE(lobby.leadershipMode || lobby.neutralArmySizePercent || lobby.recruitmentGrowthPercent
		|| lobby.governors || lobby.daysMarch || lobby.caravans || lobby.fogOfWar);
	EXPECT_FALSE(lobby.cheatsAllowed);
	EXPECT_TRUE(lobby.unlimitedReplay);

	// The tournament belongs to the mode chosen in the main menu.
	lobby.tournament = tournament::Request::withDefaults();
	EXPECT_TRUE(newHorizonsLobbyDefaults::isBuiltIn(lobby));
	newHorizonsLobbyDefaults::restoreBuiltIn(lobby);
	EXPECT_TRUE(lobby.tournament);

	// Explicit requests that equal the defaults read as built-in too: nothing to restore.
	ExtraOptionsInfo explicitDefaults;
	explicitDefaults.leadershipMode = LeadershipMode::HARD;
	explicitDefaults.daysMarch = true;
	EXPECT_TRUE(newHorizonsLobbyDefaults::isBuiltIn(explicitDefaults));
}
