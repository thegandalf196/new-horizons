/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/lobby/NewHorizonsLobbyDefaults.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/json/JsonNode.h"

namespace
{
newHorizonsLobbyDefaults::Values lobbyDefaultsTestValues()
{
	newHorizonsLobbyDefaults::Values values;
	values.leadershipMode = LeadershipMode::HARD;
	values.neutralArmySizePercent = 60;
	values.governors = false;
	values.daysMarch = false;
	values.caravans = false;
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
	EXPECT_EQ(opened.request->leadershipMode, LeadershipMode::HARD);
	EXPECT_EQ(opened.request->neutralArmySizePercent, 60);
	EXPECT_EQ(opened.request->governors, false);
	EXPECT_EQ(opened.request->daysMarch, false);
	EXPECT_EQ(opened.request->caravans, false);
	// Options of other tabs travel in the same request and must stay as they are.
	EXPECT_FALSE(opened.request->cheatsAllowed);
	EXPECT_TRUE(opened.request->unlimitedReplay);

	// The host admitted the request: nothing more to send or to store.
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
	const auto changed = session.update(lobby, stored);
	EXPECT_FALSE(changed.request);
	ASSERT_TRUE(changed.store);
	auto expected = lobbyDefaultsTestValues();
	expected.leadershipMode = LeadershipMode::NO;
	expected.neutralArmySizePercent = 35;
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
	mistyped["governors"].String() = "off";
	mistyped["daysMarch"].Integer() = 0;
	mistyped["caravans"].Struct();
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

TEST(NewHorizonsLobbyDefaults, UncheckingClearsTheStoredDefault)
{
	const JsonNode cleared = newHorizonsLobbyDefaults::cleared();
	EXPECT_FALSE(newHorizonsLobbyDefaults::read(cleared));
	EXPECT_EQ(cleared["leadershipMode"].String(), "soft");
	EXPECT_EQ(cleared["neutralArmySizePercent"].Integer(), 0);
	EXPECT_TRUE(cleared["governors"].Bool());
	EXPECT_TRUE(cleared["daysMarch"].Bool());
	EXPECT_TRUE(cleared["caravans"].Bool());

	// With nothing stored the next lobby keeps the built-in options and stores nothing.
	newHorizonsLobbyDefaults::LobbySession session;
	ExtraOptionsInfo lobby;
	const auto opened = session.update(lobby, newHorizonsLobbyDefaults::read(cleared));
	EXPECT_FALSE(opened.request);
	EXPECT_FALSE(opened.store);
	lobby.leadershipMode = LeadershipMode::HARD;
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
	EXPECT_EQ(required.size(), cleared.Struct().size());
	for(const auto & [name, value] : cleared.Struct())
	{
		EXPECT_TRUE(required.count(name)) << name;
		EXPECT_EQ(declared["properties"][name]["default"], value) << name;
	}
}
