/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt and AUTHORS. */
#include "StdInc.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/BattleAISelection.h"
#include "../../lib/callback/CAdventureAI.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/json/JsonUtils.h"
#include "../../AI/BattleAI/BattleSearchPolicy.h"
#include <stdexcept>
#include <typeinfo>

TEST(BattleAISelectionTest, HumanQuickCombatKeepsExistingReplayAndForceRules)
{
	using battleAISelection::automaticBattle;
	EXPECT_FALSE(automaticBattle(true, false, true, false, false));
	EXPECT_FALSE(automaticBattle(true, false, false, true, false));
	EXPECT_TRUE(automaticBattle(true, true, true, false, false));
	EXPECT_TRUE(automaticBattle(true, true, false, true, false));
	EXPECT_TRUE(automaticBattle(true, false, false, false, true));
	EXPECT_FALSE(automaticBattle(true, true, false, false, false));
}

TEST(BattleAISelectionTest, BattlesWithoutHumansAreAutomaticWithoutQuickToggle)
{
	// Covers both AI versus AI and AI versus a neutral guard: neither has a human participant.
	EXPECT_TRUE(battleAISelection::automaticBattle(false, false, false, false, false));
}

namespace
{
std::vector<PlayerColor> seats()
{
	return {PlayerColor(0), PlayerColor(1), PlayerColor(7), PlayerColor::NEUTRAL};
}

/// A profile written by an older version: every stored choice names a legacy controller.
JsonNode legacyProfile()
{
	JsonNode config;
	config["ai"]["adventureAlliedAI"].String() = "Nullkiller2";
	config["ai"]["adventureEnemyAI"].String() = "Nullkiller2";
	config["ai"]["quickCombatAI"].String() = "BattleAIQuick";
	config["ai"]["combatEnemyAI"].String() = "BattleAI";
	config["ai"]["combatAlliedAI"].String() = "StupidAI";
	config["ai"]["combatNeutralAI"].String() = "BattleAIBeamOne";
	return config;
}

/// EmptyAI is always registered, so the adventure override does not depend on the build's legacy libraries.
std::string otherAdventureAI()
{
	return AIFactory::isAvailableAdventureAI("Nullkiller2") ? "Nullkiller2" : "EmptyAI";
}
}

TEST(BattleAISelectionTest, StoredLegacyControllersResolveToNewHorizons)
{
	using namespace battleAISelection;
	const JsonNode config = legacyProfile();
	for(const PlayerColor seat : seats())
	{
		EXPECT_FALSE(commandLineAdventureAI(config, seat));
		EXPECT_FALSE(commandLineBattleAI(config, seat));
		EXPECT_EQ(adventureAIName(config, seat), "HorizonsAI");
		EXPECT_EQ(battleAIName(config, seat), "HorizonsBattleAI");
	}
}

TEST(BattleAISelectionTest, RemovedControllerInAProfileResolvesToTheDefault)
{
	const std::string schema = "vcmi:settings";
	const auto keys = {"combatEnemyAI", "combatAlliedAI", "combatNeutralAI", "quickCombatAI"};
	JsonNode original = legacyProfile();
	for(const auto * key : keys)
		original["ai"][key].String() = "MMAI";
	const auto text = original.toCompactString();
	JsonNode config(text.data(), text.size(), "Legacy AI settings");
	SettingsStorage::normalize(config, schema);
	ASSERT_TRUE(JsonUtils::validate(config, schema, "settings"));
	for(const auto * key : keys)
		EXPECT_EQ(config["ai"][key].String(), "HorizonsBattleAI");
	EXPECT_EQ(config["ai"]["adventureEnemyAI"].String(), "Nullkiller2");
	for(const auto seat : seats())
		EXPECT_EQ(battleAISelection::battleAIName(config, seat), "HorizonsBattleAI");
	JsonUtils::minimize(config, schema);
	EXPECT_EQ(config.toCompactString().find("MMAI"), std::string::npos);
}

TEST(BattleAISelectionTest, SavedRemovedControllerUsesTheDefaultFactoryType)
{
	EXPECT_FALSE(AIFactory::isAvailableBattleAI("MMAI"));
	const auto saved = AIFactory::createBattleAI("MMAI");
	const auto current = AIFactory::createBattleAI("HorizonsBattleAI");
	ASSERT_TRUE(saved);
	ASSERT_TRUE(current);
	const auto & restored = *saved;
	const auto & expected = *current;
	EXPECT_TRUE(typeid(restored) == typeid(expected));
}

TEST(BattleAISelectionTest, AvailableCommandLineControllersRemainSelectable)
{
	using namespace battleAISelection;
	JsonNode config;
	config["session"]["headless"].Bool() = true;
	for(const auto * battle : {"HorizonsBattleAI", "BattleAI", "BattleAIQuick"})
	{
		ASSERT_FALSE(setCommandLineControllers(config["session"], {{"EmptyAI"}, {battle}, battle}));
		EXPECT_EQ(commandLineAdventureAI(config, PlayerColor(0)), "EmptyAI");
		EXPECT_EQ(commandLineBattleAI(config, PlayerColor(0)), battle);
		EXPECT_EQ(commandLineBattleAI(config, PlayerColor::NEUTRAL), battle);
	}
}

TEST(BattleAISelectionTest, CommandLineOverrideWinsForExactlyTheNamedSeats)
{
	using namespace battleAISelection;
	JsonNode config = legacyProfile();
	config["session"]["headless"].Bool() = true;
	ASSERT_FALSE(setCommandLineControllers(config["session"],
		{{"HorizonsAI", otherAdventureAI()}, {"BattleAI", "BattleAIQuick"}, "BattleAI"}));

	EXPECT_EQ(adventureAIName(config, PlayerColor(0)), "HorizonsAI");
	EXPECT_EQ(adventureAIName(config, PlayerColor(1)), otherAdventureAI());
	EXPECT_EQ(battleAIName(config, PlayerColor(0)), "BattleAI");
	EXPECT_EQ(battleAIName(config, PlayerColor(1)), "BattleAIQuick");
	EXPECT_EQ(battleAIName(config, PlayerColor::NEUTRAL), "BattleAI");
	// Colors beyond the given lists fall back to New Horizons, not to the stored profile.
	EXPECT_EQ(adventureAIName(config, PlayerColor(2)), "HorizonsAI");
	EXPECT_EQ(battleAIName(config, PlayerColor(2)), "HorizonsBattleAI");
	EXPECT_EQ(adventureAIName(config, PlayerColor::NEUTRAL), "HorizonsAI");
}

TEST(BattleAISelectionTest, NeutralOverrideIsIndependentOfPlayerOverrides)
{
	using namespace battleAISelection;
	JsonNode config = legacyProfile();
	config["session"]["headless"].Bool() = true;
	ASSERT_FALSE(setCommandLineControllers(config["session"], {{}, {"BattleAI"}, std::nullopt}));
	EXPECT_EQ(battleAIName(config, PlayerColor(0)), "BattleAI");
	EXPECT_EQ(battleAIName(config, PlayerColor::NEUTRAL), "HorizonsBattleAI");
}

TEST(BattleAISelectionTest, OverrideChannelIsIgnoredOutsideAHeadlessRun)
{
	using namespace battleAISelection;
	JsonNode config = legacyProfile();
	ASSERT_FALSE(setCommandLineControllers(config["session"], {{otherAdventureAI()}, {"BattleAI"}, "BattleAI"}));
	for(const PlayerColor seat : seats())
	{
		EXPECT_EQ(adventureAIName(config, seat), "HorizonsAI");
		EXPECT_EQ(battleAIName(config, seat), "HorizonsBattleAI");
	}
}

TEST(BattleAISelectionTest, EachCommandLineReplacesTheWholeChannel)
{
	using namespace battleAISelection;
	JsonNode config = legacyProfile();
	config["session"]["headless"].Bool() = true;
	// Values that did not come from this command line, e.g. a hand-edited settings file.
	config["session"]["ai"].Vector().emplace_back("EmptyAI");
	config["session"]["battle-ai"].Vector().emplace_back("StupidAI");
	config["session"]["neutral-battle-ai"].String() = "StupidAI";

	ASSERT_FALSE(setCommandLineControllers(config["session"], {}));
	for(const PlayerColor seat : seats())
	{
		EXPECT_EQ(adventureAIName(config, seat), "HorizonsAI");
		EXPECT_EQ(battleAIName(config, seat), "HorizonsBattleAI");
	}
}

TEST(BattleAISelectionTest, RejectedCommandLineNamesTheOptionAndLeavesNoOverride)
{
	using namespace battleAISelection;
	const auto expectRejected = [](const CommandLineControllers & requested, const std::string & option, const std::string & name)
	{
		JsonNode config = legacyProfile();
		config["session"]["headless"].Bool() = true;
		ASSERT_FALSE(setCommandLineControllers(config["session"], {{"HorizonsAI"}, {"BattleAI"}, "BattleAI"}));
		const auto message = setCommandLineControllers(config["session"], requested);
		ASSERT_TRUE(message);
		EXPECT_NE(message->find("--" + option + ": " + name), std::string::npos) << *message;
		for(const PlayerColor seat : seats())
		{
			EXPECT_EQ(adventureAIName(config, seat), "HorizonsAI");
			EXPECT_EQ(battleAIName(config, seat), "HorizonsBattleAI");
		}
	};
	expectRejected({{"HorizonsAI", "NoSuchAI"}, {"BattleAI"}, std::nullopt}, "ai", "NoSuchAI");
	expectRejected({{"MMAI"}, {}, std::nullopt}, "ai", "MMAI");
	expectRejected({{}, {"BattleAI", "MMAI"}, std::nullopt}, "battle-ai", "MMAI");
	expectRejected({{}, {"BattleAI"}, "MMAI"}, "neutral-battle-ai", "MMAI");
	// Registered controllers outside the maintained comparison profiles are not selectable either.
	expectRejected({{}, {"BattleAI", "BattleAIBeamOne"}, std::nullopt}, "battle-ai", "BattleAIBeamOne");
	expectRejected({{}, {""}, std::nullopt}, "battle-ai", "");
	expectRejected({{}, {}, "EmptyAI"}, "neutral-battle-ai", "EmptyAI");
}

namespace
{
class SelectionAdventureAI final : public CAdventureAI
{
public:
	mutable unsigned ordinaryReads = 0;
	std::string getBattleAIName() const override { ++ordinaryReads; return "EmptyAI"; }
	void heroGotLevel(const CGHeroInstance *, PrimarySkill, std::vector<SecondarySkill> &,
		const std::vector<newHorizonsHeroes::PerkOfferCandidate> &, QueryID) override {}
	void heroGotFourOfferLevel(const CGHeroInstance *, PrimarySkill,
		const newHorizonsHeroes::FourOfferProgressionOffer &, QueryID, bool, QueryID, int) override {}
	void commanderGotLevel(const CCommanderInstance *, std::vector<ui32>, QueryID) override {}
	void showBlockingDialog(const std::string &, const std::vector<Component> &, QueryID,
		int, bool, bool, bool) override {}
	void showGarrisonDialog(const CArmedInstance *, const CGHeroInstance *, bool, QueryID,
		const MetaString &) override {}
	void showTeleportDialog(const CGHeroInstance *, TeleportChannelID, TTeleportExitsList, bool, QueryID) override {}
	void showMapObjectSelectDialog(QueryID, const Component &, const MetaString &, const MetaString &,
		const std::vector<ObjectInstanceID> &) override {}
	std::optional<BattleAction> makeSurrenderRetreatDecision(const BattleID &,
		const BattleStateInfoForRetreat &) override { return std::nullopt; }
};

void startEmptyBattle(SelectionAdventureAI & ai, BattleID id)
{
	ai.battleStart(id, nullptr, nullptr, {}, nullptr, nullptr, BattleSide::ATTACKER, false);
}
}

TEST(BattleAISelectionTest, AdventureContextIsBoundToBattleAndConsumedOnFailure)
{
	SelectionAdventureAI ai;
	ai.cbc = std::make_shared<CBattleCallback>(PlayerColor(0), nullptr);
	ai.prepareBattleAISelection(BattleID(1), "EmptyAI");
	// A stale selection must neither affect another battle nor persist after rejection.
	EXPECT_THROW(startEmptyBattle(ai, BattleID(2)), std::logic_error);
	EXPECT_FALSE(ai.battleAI);
	EXPECT_EQ(ai.ordinaryReads, 0u);
	startEmptyBattle(ai, BattleID(2));
	EXPECT_NE(ai.battleAI, nullptr);
	EXPECT_EQ(ai.ordinaryReads, 1u);
	EXPECT_THROW(ai.prepareBattleAISelection(BattleID(3), "EmptyAI"), std::logic_error);
	ai.battleEnd(BattleID(2), nullptr, QueryID(-1));
	EXPECT_FALSE(ai.battleAI);
}

TEST(BattleAISelectionTest, PreparedControllerReplacesTheAdventureFallbackForOneBattle)
{
	SelectionAdventureAI ai;
	ai.cbc = std::make_shared<CBattleCallback>(PlayerColor(0), nullptr);
	ai.prepareBattleAISelection(BattleID(1), "BattleAI");
	ai.prepareBattleAISelection(BattleID(2), "EmptyAI");
	startEmptyBattle(ai, BattleID(2));
	EXPECT_NE(ai.battleAI, nullptr);
	EXPECT_EQ(ai.ordinaryReads, 0u);
	ai.battleEnd(BattleID(2), nullptr, QueryID(-1));
	startEmptyBattle(ai, BattleID(3));
	EXPECT_EQ(ai.ordinaryReads, 1u);
	ai.battleEnd(BattleID(3), nullptr, QueryID(-1));
}

TEST(BattleAISelectionTest, EmptyPreparedControllerCannotReuseThePreviousBattleChoice)
{
	SelectionAdventureAI ai;
	ai.cbc = std::make_shared<CBattleCallback>(PlayerColor(0), nullptr);
	ai.prepareBattleAISelection(BattleID(1), "BattleAI");
	EXPECT_THROW(ai.prepareBattleAISelection(BattleID(1), ""), std::invalid_argument);
	startEmptyBattle(ai, BattleID(1));
	EXPECT_EQ(ai.ordinaryReads, 1u);
	ai.battleEnd(BattleID(1), nullptr, QueryID(-1));
}

TEST(BattleAISelectionTest, LegacyProfilesStayRegisteredForCommandLineComparisons)
{
	using battleSearch::Profile;
	EXPECT_EQ(battleSearch::profileForAIName("BattleAIQuick"), Profile::BeamOneTwoActors);
	EXPECT_EQ(battleSearch::profileForAIName("BattleAI"), Profile::Full);
	EXPECT_TRUE(AIFactory::isAvailableBattleAI("BattleAI"));
	EXPECT_TRUE(AIFactory::isAvailableBattleAI("BattleAIQuick"));
	EXPECT_FALSE(battleSearch::forecastBeamOne());
	EXPECT_EQ(battleSearch::forecastFutureActors(), 0u);
}
