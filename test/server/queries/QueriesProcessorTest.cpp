#include "StdInc.h"
#include "../../OriginalDataRequirement.h"
#include "../../PerkStateFixture.h"
#include "../../hero/HistoricalLevelOfferFixture.h"

#include <gtest/gtest.h>

#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/CQuery.h"
#include "../../../server/queries/MapQueries.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/queries/QueriesProcessor.h"
#include "CGameHandler.h"

#include "mock/GameHandlerTestServer.h"
#include "mock/TinyH3MBuilder.h"
#include "mock/TinyMapGameTest.h"

#include "lib/battle/BattleInfo.h"
#include "lib/callback/GameRandomizer.h"
#include "lib/GameConstants.h"
#include "lib/CSkillHandler.h"
#include "lib/entities/hero/NewHorizonsHeroRules.h"
#include "lib/gameState/CGameState.h"
#include "lib/mapObjects/CGDwelling.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapping/CMap.h"
#include "lib/networkPacks/PacksForClient.h"
#include "lib/modding/CModHandler.h"

#ifdef ENABLE_NULLKILLER2_AI
#include "../../../lib/callback/AIFactory.h"
#include "../../../lib/callback/CCallback.h"
#include "../../../lib/callback/CGlobalAI.h"
#include "../../../lib/callback/IClient.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/entities/hero/NewHorizonsPerkState.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/serializer/CTypeList.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/ServerNetPackVisitors.h"
#include <chrono>
#include <future>
#include <mutex>
#endif

namespace
{

enum class QueryEvent
{
	OnAdding,
	OnAdded,
	OnRemoval,
	OnExposure
};

class TestQuery;

class RecordingQueryServer final : public GameHandlerTestServer
{
public:
	using GameHandlerTestServer::GameHandlerTestServer;

	std::vector<std::string> applied;

	void applyPack(CPackForClient & pack) override
	{
		if(dynamic_cast<const HeroPerkChosen *>(&pack))
			applied.push_back("perk");
		if(dynamic_cast<const QueryResolved *>(&pack))
			applied.push_back("resolved");
		GameHandlerTestServer::applyPack(pack);
	}
};

struct RecordedEvent
{
	TestQuery * query;
	QueryEvent event;
};

class TestQuery : public CQuery
{
public:
	TestQuery(CGameHandler * gh, std::initializer_list<PlayerColor> affectedPlayers, QueryType type)
		: CQuery(gh, type)
	{
		for(auto player : affectedPlayers)
			players.push_back(player);
	}

	TestQuery(CGameHandler * gh, PlayerColor player, QueryType type)
		: CQuery(gh, type)
	{
		players.push_back(player);
	}

	std::vector<RecordedEvent> * sharedEventLog = nullptr;
	std::vector<QueryEvent> events;
	std::vector<PlayerColor> onAddingCalls;
	std::vector<PlayerColor> onAddedCalls;
	std::vector<PlayerColor> onRemovalCalls;
	std::vector<QueryPtr> exposureArgs;
	bool popOnExposure = false;
	bool addReplacementOnRemoval = false;
	QueryPtr replacementQuery;

	void onAdding(PlayerColor color) override
	{
		events.push_back(QueryEvent::OnAdding);
		onAddingCalls.push_back(color);
		if(sharedEventLog)
			sharedEventLog->push_back({this, QueryEvent::OnAdding});
	}

	void onAdded(PlayerColor color) override
	{
		events.push_back(QueryEvent::OnAdded);
		onAddedCalls.push_back(color);
		if(sharedEventLog)
			sharedEventLog->push_back({this, QueryEvent::OnAdded});
	}

	void onRemoval(PlayerColor color) override
	{
		events.push_back(QueryEvent::OnRemoval);
		onRemovalCalls.push_back(color);

		if(addReplacementOnRemoval && replacementQuery)
			owner->addQuery(replacementQuery);

		if(sharedEventLog)
			sharedEventLog->push_back({this, QueryEvent::OnRemoval});
	}

	void onExposure(QueryPtr topQuery) override
	{
		events.push_back(QueryEvent::OnExposure);
		exposureArgs.push_back(topQuery);

		if(sharedEventLog)
			sharedEventLog->push_back({this, QueryEvent::OnExposure});

		if(popOnExposure)
			owner->popIfTop(*this);
	}
};

class QueriesProcessorTest : public ::testing::Test
{
protected:
	GameHandlerTestServer server;
	CGameHandler gh{server};
	QueriesProcessor & queries = *gh.queries;

	void SetUp() override
	{
		// This query-only fixture has no game state for the turn-start scheduler.
		queries.setListener(nullptr);
	}
};

class NeutralDwellingBattleQueryTest : public TinyMapGameTest
{
protected:
	void startGame()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder
			.size(36, false)
			.playerActive(PlayerColor(0))
			.playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(0), PlayerColor(0))
			.heroGarrison({{CreatureID(0), 10}})
			.dwelling({7, 5, 0}, MapObjectSubID(0), PlayerColor(1));

		startWithMap(std::move(builder));
	}
};

// Authority needs a positive captured weight even in an isolated offer pool.
constexpr auto AUTHORITY_SKILL = "new-horizons:authority";

void excludeAuthorityFromMap(CGameState & game, CGHeroInstance * hero)
{
	const SecondarySkill authority(SecondarySkill::decode(AUTHORITY_SKILL));
	ASSERT_GE(authority.getNum(), 0);
	ASSERT_GT(newHorizonsHeroes::skillOfferWeight(hero->getPrimaryGrowthRules(), authority).value_or(0), 0);
	ASSERT_EQ(hero->getSecSkillLevel(authority), MasteryLevel::NONE);
	game.getMap().allowedAbilities.erase(authority);
	ASSERT_FALSE(hero->canLearnSkill(authority));
}

class NewHorizonsFactionSkillQueryTest : public TinyMapGameTest
{
protected:
	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	}

	void prepareBasicUpgrade(CGHeroInstance * hero, SecondarySkill skill)
	{
		auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
		state.replaceRules(historicalLevelOffer::beforeRerolls());
		const auto id = SecondarySkill::encode(skill.getNum());
		if(!state.hasPerkForTier(id, 1))
		{
			const auto choices = state.candidatesForSkillTier(id, 1);
			ASSERT_FALSE(choices.empty());
			hero->applyPerkSelection(choices.front().selection);
		}
		ASSERT_TRUE(state.canAdvanceSkillNormally(id, MasteryLevel::BASIC));
	}

	void startGame(HeroTypeID heroType = HeroTypeID(16))
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder
			.size(36, false)
			.playerActive(PlayerColor(0))
			.hero({5, 5, 0}, heroType, PlayerColor(0))
			.heroGarrison({{CreatureID(0), 10}});
		startWithMap(std::move(builder));
	}
};

#ifdef ENABLE_NULLKILLER2_AI
class NewHorizonsPerkAITest : public TinyMapGameTest
{
protected:
	bool historicalR2 = false;
	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			historicalLevelOffer::heroes());
		auto perks = historicalLevelOffer::perks();
		if(historicalR2)
		{
			perks.Struct().erase("perkProgressionPolicyVersion");
			perks.setOverrideFlag(true); // Capture absence; do not merge installed strict defaults back in.
		}
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_MASTERIES, JsonNode());
	}

	void configurePlayer(PlayerSettings & settings) const override
	{
		if(settings.color == PlayerColor(1))
			settings.connectedPlayerIDs.clear();
	}

	void isolatePerkDevelopment(CGameHandler & handler, CGHeroInstance * hero)
	{
		for(int index = 0; index < LIBRARY->skillh->size(); ++index)
			handler.changeSecSkill(hero, SecondarySkill(index), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
		auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
		ASSERT_TRUE(newHorizonsHeroes::usesR2PerkOffers(state.getRules()));
		state.replaceSelected({});
		ASSERT_NO_THROW(state.validate());
		// Isolate perk valuation from Skill rolls; preserve the current R2
		// registry and every key in the captured parent-weight reference table.
		auto growth = hero->getPrimaryGrowthRules();
		for(auto & [skillId, weight] : growth["skillOfferWeights"].Struct())
			if(skillId != AUTHORITY_SKILL)
				weight.Integer() = 0;
		hero->replaceCapturedPrimaryGrowthRules(growth);
		ASSERT_NO_FATAL_FAILURE(excludeAuthorityFromMap(*gameState(), hero));
	}

	std::tuple<int, bool, std::string> answerPerkQuery(CGameHandler & handler,
		const CGHeroInstance * hero, const std::shared_ptr<CHeroLevelUpDialogQuery> & query);

	void startHistoricalR2Game(HeroTypeID heroType)
	{
		historicalR2 = true; // Capture before initialization; never replace a live hero's rules.
		RecordProperty("capturedProgression", "historical R2: strict progression marker absent");
		startGame(heroType);
		const auto * hero = findHeroByOwner(PlayerColor(1));
		ASSERT_NE(hero, nullptr);
		ASSERT_FALSE(hero->getPerkState().getRules().Struct().contains("perkProgressionPolicyVersion"));
		ASSERT_TRUE(newHorizonsHeroes::usesR2PerkOffers(hero->getPerkState().getRules()));
		ASSERT_FALSE(newHorizonsHeroes::usesStrictPerkProgression(hero->getPerkState().getRules()));
		ASSERT_FALSE(gameState()->getHeroPerkRules().Struct().contains("perkProgressionPolicyVersion"));
		ASSERT_FALSE(gameState()->getMap().getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS)
			.Struct().contains("perkProgressionPolicyVersion"));
	}

	void startGame(HeroTypeID heroType = HeroTypeID(0))
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder
			.size(36, false)
			.playerActive(PlayerColor(0))
			.playerActive(PlayerColor(1))
			.hero({5, 5, 0}, heroType, PlayerColor(1))
			.heroGarrison({{CreatureID(0), 10}});
		startWithMap(std::move(builder));
	}
};

class PerkLevelUpEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;

public:
	explicit PerkLevelUpEnvironment(std::shared_ptr<CGameState> state)
		: state(std::move(state))
	{
	}

	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class PerkLevelUpLoopback final : public IClient
{
	CGameHandler & handler;
	std::once_flag completion;

public:
	struct Result
	{
		int choice = -1;
		bool accepted = false;
		std::string error;
	};

	std::weak_ptr<CGlobalAI> ai;
	std::promise<Result> completed;

	explicit PerkLevelUpLoopback(CGameHandler & handler)
		: handler(handler)
	{
	}

	void complete(Result result) noexcept
	{
		try
		{
			std::call_once(completion, [this, result = std::move(result)]() mutable
			{
				try
				{
					completed.set_value(std::move(result));
				}
				catch(...)
				{
					// The test must never let a transport failure escape an AI task.
				}
			});
		}
		catch(...)
		{
			// The test must never let a transport failure escape an AI task.
		}
	}

	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &, const BattleStateInfoForRetreat &) override
	{
		return std::nullopt;
	}

	int sendRequest(const CPackForServer & outgoing, PlayerColor player, bool waitTillRealize) override
	{
		constexpr int request = 17;
		try
		{
			const auto * reply = dynamic_cast<const QueryReply *>(&outgoing);
			if(!reply || reply->player != player || !waitTillRealize)
				throw std::runtime_error("Unexpected perk AI request");

			QueryReply pack = *reply;
			pack.requestID = request;
			const auto controller = ai.lock();
			if(!controller)
				throw std::runtime_error("Missing perk AI controller");
			controller->requestSent(&pack, request);

			ApplyGhNetPackVisitor visitor(handler, GameConnectionID::FIRST_CONNECTION);
			pack.visitTyped(visitor);
			PackageApplied ack;
			ack.player = player;
			ack.requestID = request;
			ack.packType = CTypeList::getInstance().getTypeID<QueryReply>(nullptr);
			ack.result = visitor.getResult();
			controller->requestRealized(&ack);
			complete({pack.reply.value_or(-1), visitor.getResult(), {}});
		}
		catch(const std::exception & error)
		{
			complete({-1, false, error.what()});
		}
		catch(...)
		{
			complete({-1, false, "unknown perk AI transport failure"});
		}
		return request;
	}
};

std::tuple<int, bool, std::string> NewHorizonsPerkAITest::answerPerkQuery(CGameHandler & handler,
	const CGHeroInstance * hero, const std::shared_ptr<CHeroLevelUpDialogQuery> & query)
{
	auto transport = std::make_shared<PerkLevelUpLoopback>(handler);
	const auto callback = makeCallback(hero->getOwner(), transport.get());
	const auto ai = AIFactory::createAdventureAI("Nullkiller2");
	transport->ai = ai;
	ai->initGameInterface(std::make_shared<PerkLevelUpEnvironment>(gameState()), callback);
	auto result = transport->completed.get_future();
	ai->heroGotLevel(hero, query->hlu.primskill, query->hlu.skills, query->hlu.perks, query->queryID);
	const auto ready = result.wait_for(std::chrono::seconds(10));
	ai->finish();
	if(ready != std::future_status::ready)
		return {-1, false, "Nullkiller did not answer the perk query"};
	const auto outcome = result.get();
	return {outcome.choice, outcome.accepted, outcome.error};
}

class NewHorizonsPerkAIJourneyTest : public NewHorizonsPerkAITest
{
	// A separate map/hero lifetime for every ratio; no isolated development or
	// offer rewriting. Masteries remain disabled by the parent fixture.
	double preferenceRatio = 2.0;

	void mapLoaded(CMap * loaded) override
	{
		NewHorizonsPerkAITest::mapLoaded(loaded);
		auto rules = loaded->getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS);
		rules["perkOfferNormalization"]["maximumPreferenceRatio"].Float() = preferenceRatio;
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, rules);
	}

	static void recordOffer(JsonNode & row, const HeroLevelUp & offer)
	{
		row["perkOfferSeed"].String() = std::to_string(offer.perkOfferSeed);
		for(const auto skill : offer.skills)
			row["offeredSkills"].Vector().push_back(JsonNode(SecondarySkill::encode(skill.getNum())));
		for(const auto & perk : offer.perks)
		{
			JsonNode candidate;
			candidate["skill"].String() = perk.selection.skillId;
			candidate["perk"].String() = perk.selection.perkId;
			candidate["tier"].Integer() = perk.requiredRank;
			row["offeredPerks"].Vector().push_back(candidate);
		}
	}

	static JsonNode snapshot(const CGHeroInstance & hero, const JsonNode & weights)
	{
		const auto & state = hero.getPerkState();
		JsonNode result;
		for(const auto & [skillId, weight] : weights.Struct())
		{
			auto & parent = result[skillId];
			const auto rank = hero.getPerkSkillRank(skillId);
			parent["rank"].Integer() = rank;
			parent["ordinaryAdvanceUnlocked"].Bool() = state.canAdvanceSkillNormally(skillId, rank);
			int selectedCount = 0;
			for(const auto & selected : state.getSelected())
			{
				if(selected.skillId != skillId)
					continue;
				++selectedCount;
				parent["selected"].Vector().push_back(JsonNode(selected.perkId));
				const auto definition = newHorizonsHeroes::perkDefinition(state.getRules(), skillId, selected.perkId);
				if(definition)
					parent["selectedTier"].Vector().push_back(JsonNode(static_cast<double>(newHorizonsHeroes::perkRequiredRank(definition->requiredRank))));
			}
			parent["perkCapacityFull"].Bool() = selectedCount >= state.getRules()["maxPerksPerSkill"].Integer();
		}
		return result;
	}

protected:
	void runJourney(const std::string & heroId, const std::string & classId, double ratio)
	{
		preferenceRatio = ratio;
		startGame(HeroTypeID(HeroTypeID::decode(heroId)));
		auto * hero = findHeroByOwner(PlayerColor(1));
		ASSERT_NE(hero, nullptr);
		ASSERT_EQ(hero->getHeroClassID(), HeroClassID(HeroClassID::decode(classId)));
		ASSERT_EQ(hero->level, 1);
		const auto & state = hero->getPerkState();
		ASSERT_TRUE(newHorizonsHeroes::usesR2PerkOffers(state.getRules()));
		auto expectedRules = historicalLevelOffer::perks();
		ASSERT_TRUE(newHorizonsHeroes::usesStrictPerkProgression(state.getRules()));
		ASSERT_FALSE(newHorizonsHeroes::usesFourOfferProgression(state.getRules()));
		ASSERT_FALSE(newHorizonsHeroes::usesUnifiedSkillProgression(state.getRules()));
		expectedRules["perkOfferNormalization"]["maximumPreferenceRatio"].Float() = ratio;
		ASSERT_EQ(state.getRules(), expectedRules);
		const JsonNode heroRules(JsonPath::builtin("config/newHorizonsHeroes"));
		const auto initialWeights = hero->getPrimaryGrowthRules()["skillOfferWeights"];
		ASSERT_EQ(initialWeights.Struct().size(), newHorizonsHeroes::PERK_QUARTERMASTER_SKILL_COUNT);
		ASSERT_EQ(initialWeights, heroRules["skillOfferWeights"][classId]);
		ASSERT_EQ(state.getSelected().size(), 1u);
		EXPECT_EQ(state.getSelected().front().perkId, heroId == "core:solmyr"
			? "new-horizons:havocMagic.stormcaller" : "new-horizons:warMachines.masterGunner");
		ASSERT_EQ(hero->secSkills.size(), 2u);
		for(const auto & skillId : heroId == "core:solmyr"
			? std::vector<std::string>{"new-horizons:metamagic", "new-horizons:havocMagic"}
			: std::vector<std::string>{"new-horizons:divineMandate", "new-horizons:warMachines"})
		{
			ASSERT_EQ(hero->getPerkSkillRank(skillId), MasteryLevel::BASIC);
		}

		GameHandlerTestServer server(gameState(), hero->getOwner());
		CGameHandler handler(server, gameState());
		handler.randomizer->setSeed(17); // Once, before the first advancement roll.
		const auto rngHex = [&]
		{
			CMemorySerializer memory;
			memory.oser & *handler.randomizer;
			std::string result;
			for(auto byte : memory.extractBuffer())
			{
				const auto value = std::to_integer<unsigned>(byte);
				result += "0123456789abcdef"[value >> 4];
				result += "0123456789abcdef"[value & 15];
			}
			return result;
		};

		RecordProperty("scope", "synthetic XP; canonical starting Skills/perks/weights; masteries disabled; not a campaign");
		RecordProperty("armyScope", "fixture 10 Pikemen, not the authored starting army; AI army-sensitive valuations use this fixture");
		RecordProperty("aiLifetime", "new interface per level; not persistent campaign AI memory");
		RecordProperty("hero", heroId);
		RecordProperty("class", classId);
		RecordProperty("seed", 17);
		RecordProperty("initialRngHex", rngHex());
		RecordProperty("initialDevelopment", snapshot(*hero, initialWeights).toCompactString());
		int acceptedDecisions = 0;
		int automaticLevels = 0;
		for(int level = 2; level <= 20 || handler.queries->topQuery(hero->getOwner()); ++level)
		{
			SCOPED_TRACE(level);
			ASSERT_LE(level, 23) << "Only one authored three-level Prodigy award can extend this journey";
			JsonNode row;
			row["before"] = snapshot(*hero, initialWeights);
			const auto selectedBefore = state.getSelected();
			const auto stateBefore = state;
			auto queued = handler.queries->topQuery(hero->getOwner());
			if(queued)
			{
				++automaticLevels;
				EXPECT_TRUE(state.hasSelection("new-horizons:learning", "new-horizons:learning.prodigy"));
			}
			else
			{
				ASSERT_EQ(hero->level, level - 1);
				hero->setExperience(LIBRARY->heroh->reqExp(level), ChangeValueMode::ABSOLUTE);
				handler.levelUpHero(hero);
				queued = handler.queries->topQuery(hero->getOwner());
			}
			auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(queued);
			ASSERT_NE(query, nullptr);
			ASSERT_EQ(query->hlu.reachedLevel, level);
			handler.onAdvInterfaceReady(hero->getOwner());
			ASSERT_TRUE(query->prompted);
			recordOffer(row, query->hlu);
			const auto [choice, accepted, error] = answerPerkQuery(handler, hero, query);
			row["choice"].Integer() = choice;
			row["accepted"].Bool() = accepted;
			row["error"].String() = error;
			row["after"] = snapshot(*hero, initialWeights);
			RecordProperty("level" + std::to_string(level), row.toCompactString());
			ASSERT_TRUE(accepted) << error;
			ASSERT_GE(choice, 0);
			ASSERT_LT(static_cast<size_t>(choice), query->hlu.skills.size() + query->hlu.perks.size());
			++acceptedDecisions;
			const auto pending = handler.queries->topQuery(hero->getOwner());
			EXPECT_EQ(hero->level, level + (pending ? 1 : 0));
			if(pending)
			{
				const auto continuation = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(pending);
				ASSERT_NE(continuation, nullptr);
				EXPECT_EQ(continuation->hlu.reachedLevel, level + 1);
			}
			ASSERT_NO_THROW(state.validate());
			EXPECT_EQ(hero->getPrimaryGrowthRules()["skillOfferWeights"], initialWeights);
			if(static_cast<size_t>(choice) < query->hlu.skills.size())
			{
				const auto skillId = SecondarySkill::encode(query->hlu.skills.at(choice).getNum());
				const int newRank = row["before"][skillId]["rank"].Integer() + 1;
				EXPECT_EQ(hero->getPerkSkillRank(skillId), newRank);
				// Historical nonhuman rank completion fills each missing available
				// tier with its first candidate; current four-offer rules do not.
				auto expected = stateBefore;
				for(int tier = 1; tier <= newRank; ++tier)
				{
					if(expected.hasPerkForTier(skillId, tier)) continue;
					const auto candidates = expected.candidatesForSkillTier(skillId, tier);
					if(!candidates.empty())
						expected.select(skillId, candidates.front().selection.perkId, newRank);
				}
				EXPECT_EQ(state.getSelected(), expected.getSelected());
			}
			else
			{
				ASSERT_EQ(state.getSelected().size(), selectedBefore.size() + 1);
				EXPECT_TRUE(std::equal(selectedBefore.begin(), selectedBefore.end(), state.getSelected().begin()));
				EXPECT_EQ(state.getSelected().back(), query->hlu.perks.at(choice - query->hlu.skills.size()).selection);
			}
			for(const auto & [skillId, weight] : initialWeights.Struct())
			{
				const bool chosenRank = static_cast<size_t>(choice) < query->hlu.skills.size()
					&& skillId == SecondarySkill::encode(query->hlu.skills.at(choice).getNum());
				EXPECT_EQ(hero->getPerkSkillRank(skillId), row["before"][skillId]["rank"].Integer() + (chosenRank ? 1 : 0));
			}
		}
		EXPECT_EQ(automaticLevels, state.hasSelection("new-horizons:learning", "new-horizons:learning.prodigy") ? 3 : 0);
		EXPECT_EQ(hero->level, acceptedDecisions + 1);
		EXPECT_GE(hero->level, 20);
		EXPECT_FALSE(handler.queries->topQuery(hero->getOwner()));
		RecordProperty("acceptedDecisions", acceptedDecisions);
		RecordProperty("automaticProdigyLevels", automaticLevels);
		RecordProperty("finalRngHex", rngHex()); // Real offers consume RNG; not a zero-draw oracle.
	}
};
#endif

}

TEST_F(QueriesProcessorTest, topQuery_returnsNullWhenPlayerHasNoQueries)
{
	EXPECT_EQ(queries.topQuery(PlayerColor(1)), nullptr);
}

TEST_F(NeutralDwellingBattleQueryTest, ownedDwellingUsesNeutralBattleSideWithoutNeutralQuery)
{
	startGame();

	auto * hero = findHeroByOwner(PlayerColor(0));
	auto * dwelling = findFirst<CGDwelling>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(dwelling, nullptr);
	ASSERT_TRUE(dwelling->setCreature(SlotID(0), CreatureID(1), 10));

	GameHandlerTestServer server(gameState());
	CGameHandler gh(server, gameState());

	gh.battles->startBattle(hero, dwelling);

	const auto * battle = gameState()->getBattle(PlayerColor(0));
	ASSERT_NE(battle, nullptr);
	EXPECT_EQ(battle->getSide(BattleSide::DEFENDER).color, PlayerColor::NEUTRAL);

	const auto attackerQuery = gh.queries->topQuery(PlayerColor(0));
	ASSERT_NE(attackerQuery, nullptr);
	EXPECT_EQ(attackerQuery->getType(), QueryType::Battle);
	ASSERT_EQ(attackerQuery->players.size(), 1);
	EXPECT_EQ(attackerQuery->players.front(), PlayerColor(0));
	EXPECT_EQ(gh.queries->topQuery(PlayerColor(1)), nullptr);
}

TEST_F(NeutralDwellingBattleQueryTest, heroLevelUpRejectsForgedChoiceIndicesBeforeRemoval)
{
	startGame();
	const auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	GameHandlerTestServer server(gameState());
	CGameHandler gh(server, gameState());
	HeroLevelUp levelUp;
	levelUp.player = PlayerColor(0);
	levelUp.heroId = hero->id;
	levelUp.skills = {SecondarySkill::ARCHERY, SecondarySkill::LOGISTICS};
	if(newHorizonsHeroes::usesPerkRules(hero->getPerkState().getRules()))
	{
		auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
		state.replaceRules(historicalLevelOffer::beforeRerolls());
		levelUp.skills = {SecondarySkill(SecondarySkill::decode("new-horizons:archery")),
			SecondarySkill(SecondarySkill::decode("new-horizons:logistics"))};
	}
	CHeroLevelUpDialogQuery query(&gh, levelUp, hero);

	EXPECT_FALSE(query.isValidReply(std::nullopt));
	EXPECT_FALSE(query.isValidReply(-1));
	EXPECT_TRUE(query.isValidReply(0));
	EXPECT_TRUE(query.isValidReply(1));
	EXPECT_FALSE(query.isValidReply(2));
	const int archeryBefore = hero->getSecSkillLevel(SecondarySkill::ARCHERY);
	const int offeredBefore = hero->getSecSkillLevel(levelUp.skills.front());
	auto liveQuery = std::make_shared<CHeroLevelUpDialogQuery>(&gh, levelUp, hero);
	gh.queries->addQuery(liveQuery);
	EXPECT_FALSE(gh.queryReply(liveQuery->queryID, 2, PlayerColor(0)));
	EXPECT_EQ(gh.queries->topQuery(PlayerColor(0)), liveQuery);
	EXPECT_EQ(hero->getSecSkillLevel(SecondarySkill::ARCHERY), archeryBefore);
	EXPECT_EQ(hero->getSecSkillLevel(levelUp.skills.front()), offeredBefore);

	levelUp.skills.clear();
	CHeroLevelUpDialogQuery emptyQuery(&gh, levelUp, hero);
	EXPECT_TRUE(emptyQuery.isValidReply(0));
	EXPECT_FALSE(emptyQuery.isValidReply(1));
}

TEST_F(NewHorizonsFactionSkillQueryTest, factionSkillRankUpIsAuthoritativeAndExcludesForeignSkills)
{
	startGame();
	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const auto ownFactionSkill = newHorizonsHeroes::factionSkill(
		hero->getPrimaryGrowthRules(), hero->getFactionID());
	const auto foreignFactionSkill = newHorizonsHeroes::factionSkill(
		hero->getPrimaryGrowthRules(), FactionID::CASTLE);
	ASSERT_TRUE(ownFactionSkill.has_value());
	ASSERT_TRUE(foreignFactionSkill.has_value());
	ASSERT_NE(*ownFactionSkill, *foreignFactionSkill);

	GameHandlerTestServer server(gameState());
	CGameHandler gameHandler(server, gameState());

	// Leave only the hero's own faction skill below Expert. The randomizer must
	// still offer it even though its legacy class probability is zero.
	for(int index = 0; index < LIBRARY->skillh->size(); ++index)
		hero->setSecSkillLevel(SecondarySkill(index), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	hero->setSecSkillLevel(*ownFactionSkill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	hero->setSecSkillLevel(*foreignFactionSkill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(prepareBasicUpgrade(hero, *ownFactionSkill));
	(void)gameHandler.randomizer->rollPrimarySkillForLevelup(hero); // seed the hero-specific RNG
	const auto choices = gameHandler.randomizer->rollSecondarySkills(hero);
	ASSERT_LE(choices.size(), 2u);
	EXPECT_EQ(std::count(choices.begin(), choices.end(), *ownFactionSkill), 1);
	EXPECT_EQ(std::count(choices.begin(), choices.end(), *foreignFactionSkill), 0);

	HeroLevelUp levelUp;
	levelUp.player = PlayerColor(0);
	levelUp.heroId = hero->id;
	levelUp.skills = {*ownFactionSkill, *foreignFactionSkill};
	CHeroLevelUpDialogQuery query(&gameHandler, levelUp, hero);
	EXPECT_TRUE(query.isValidReply(0));
	EXPECT_FALSE(query.isValidReply(1));

	// A stale reply after another authoritative transition must be rejected.
	hero->setSecSkillLevel(*ownFactionSkill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	EXPECT_FALSE(query.isValidReply(0));
}

TEST_F(NewHorizonsFactionSkillQueryTest, canonicalSkillOfferWeightsDriveSelectionAndRejectZeroWeights)
{
	startGame();
	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);

	const SecondarySkill wisdom(SecondarySkill::decode("new-horizons:wisdom"));
	const SecondarySkill offense(SecondarySkill::decode("new-horizons:offense"));
	const SecondarySkill logistics(SecondarySkill::decode("new-horizons:logistics"));
	const SecondarySkill spellcraft(SecondarySkill::decode("new-horizons:spellcraft"));
	ASSERT_GE(wisdom.getNum(), 0);
	ASSERT_GE(offense.getNum(), 0);
	ASSERT_GE(logistics.getNum(), 0);
	ASSERT_GE(spellcraft.getNum(), 0);
	ASSERT_TRUE(newHorizonsHeroes::usesSkillOfferWeights(hero->getPrimaryGrowthRules()));
	EXPECT_EQ(newHorizonsHeroes::skillOfferWeight(hero->getPrimaryGrowthRules(), wisdom), 0);
	EXPECT_EQ(newHorizonsHeroes::skillOfferWeight(hero->getPrimaryGrowthRules(), logistics), 9);
	EXPECT_EQ(newHorizonsHeroes::skillOfferWeight(hero->getPrimaryGrowthRules(), spellcraft), 3);

	GameHandlerTestServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	GameRandomizer & randomizer = *gameHandler.randomizer;
	randomizer.setSeed(17);
	const std::set<SecondarySkill> zeroAndPositive = {wisdom, offense};
	for(int i = 0; i < 32; ++i)
		EXPECT_EQ(randomizer.rollSecondarySkillForLevelup(hero, zeroAndPositive), offense);

	int logisticsDraws = 0;
	int spellcraftDraws = 0;
	randomizer.setSeed(31);
	const std::set<SecondarySkill> weighted = {logistics, spellcraft};
	for(int i = 0; i < 64; ++i)
	{
		const auto selected = randomizer.rollSecondarySkillForLevelup(hero, weighted);
		if(selected == logistics)
			++logisticsDraws;
		else if(selected == spellcraft)
			++spellcraftDraws;
		else
			FAIL() << "canonical selection returned an unexpected skill";
	}
	EXPECT_GT(logisticsDraws, spellcraftDraws);

	// A canonical level-up offer is one weighted pool: an owned skill that can
	// advance competes directly with a learnable new skill, and the second draw
	// cannot repeat the first one.
	auto rules = hero->getPrimaryGrowthRules();
	for(auto & [skill, weight] : rules["skillOfferWeights"].Struct())
		if(skill != AUTHORITY_SKILL)
			weight.Integer() = 0;
	rules["skillOfferWeights"][SecondarySkill::encode(offense.getNum())].Integer() = 4;
	rules["skillOfferWeights"][SecondarySkill::encode(spellcraft.getNum())].Integer() = 3;
	hero->replaceCapturedPrimaryGrowthRules(rules);
	for(int index = 0; index < LIBRARY->skillh->size(); ++index)
		hero->setSecSkillLevel(SecondarySkill(index), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	hero->setSecSkillLevel(offense, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(excludeAuthorityFromMap(*gameState(), hero));
	ASSERT_NO_FATAL_FAILURE(prepareBasicUpgrade(hero, offense));
	(void)randomizer.rollPrimarySkillForLevelup(hero); // seed the hero-specific RNG
	const auto combined = randomizer.rollSecondarySkills(hero);
	ASSERT_EQ(combined.size(), 2u);
	EXPECT_EQ(std::set<SecondarySkill>(combined.begin(), combined.end()),
		(std::set<SecondarySkill>{offense, spellcraft}));
}

TEST_F(NewHorizonsFactionSkillQueryTest, wizardWisdomRemainsEligibleThroughCanonicalPositiveWeight)
{
	startGame(HeroTypeID(HeroTypeID::decode("core:solmyr")));
	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);

	const SecondarySkill wisdom(SecondarySkill::decode("new-horizons:wisdom"));
	ASSERT_GE(wisdom.getNum(), 0);
	ASSERT_TRUE(newHorizonsHeroes::usesSkillOfferWeights(hero->getPrimaryGrowthRules()));
	EXPECT_EQ(newHorizonsHeroes::skillOfferWeight(hero->getPrimaryGrowthRules(), wisdom), 9);

	// The map/default-skill filter must not discard a canonical New Horizons
	// skill merely because its data definition is tagged "special" for the
	// legacy class-probability loader.  Solmyr's Wizard table makes Wisdom a
	// legal weighted offer; this is intentionally an eligibility/selection
	// check, not a guarantee that every level-up chooses it.
	EXPECT_TRUE(hero->canLearnSkill(wisdom));
	GameRandomizer randomizer(*gameState());
	randomizer.setSeed(17);
	EXPECT_EQ(randomizer.rollSecondarySkillForLevelup(hero, {wisdom}), wisdom);
}

TEST_F(NewHorizonsFactionSkillQueryTest, duplicateLegacyAliasUsesFirstSavedFactionSkillIdentity)
{
	startGame(HeroTypeID(64)); // Death Knight: Necropolis might hero.
	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const auto canonical = newHorizonsHeroes::factionSkill(
		hero->getPrimaryGrowthRules(), hero->getFactionID());
	ASSERT_TRUE(canonical.has_value());
	ASSERT_NE(*canonical, SecondarySkill::NECROMANCY);
	hero->setSecSkillLevel(*canonical, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	hero->setSecSkillLevel(SecondarySkill::NECROMANCY, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);

	GameHandlerTestServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	for(int index = 0; index < LIBRARY->skillh->size(); ++index)
		hero->setSecSkillLevel(SecondarySkill(index), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	hero->setSecSkillLevel(*canonical, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	hero->setSecSkillLevel(SecondarySkill::NECROMANCY, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(prepareBasicUpgrade(hero, *canonical));
	(void)gameHandler.randomizer->rollPrimarySkillForLevelup(hero);
	const auto choices = gameHandler.randomizer->rollSecondarySkills(hero);
	ASSERT_EQ(std::count(choices.begin(), choices.end(), *canonical), 1);
	EXPECT_EQ(std::count(choices.begin(), choices.end(), SecondarySkill::NECROMANCY), 0);

	HeroLevelUp levelUp;
	levelUp.player = PlayerColor(0);
	levelUp.heroId = hero->id;
	levelUp.skills = {*canonical, SecondarySkill::NECROMANCY};
	CHeroLevelUpDialogQuery query(&gameHandler, levelUp, hero);
	EXPECT_TRUE(query.isValidReply(0));
	EXPECT_FALSE(query.isValidReply(1));
}

TEST_F(NeutralDwellingBattleQueryTest, heroLevelUpValidatesAndAppliesOnlyTheStoredPerkOffer)
{
	startGame();
	const auto * found = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(found, nullptr);
	auto * hero = gameState()->getHero(found->id);
	ASSERT_NE(hero, nullptr);
	GameHandlerTestServer server(gameState());
	CGameHandler gh(server, gameState());

	const std::string skillId = "new-horizons:offense";
	const int decoded = SecondarySkill::decode(skillId);
	ASSERT_GE(decoded, 0);
	const SecondarySkill skill(decoded);
	ASSERT_EQ(SecondarySkill::encode(skill.getNum()), skillId);
	gh.changeSecSkill(hero, skill, 1, ChangeValueMode::ABSOLUTE);
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	state.replaceSelected({});
	state.replaceRules(historicalLevelOffer::beforeRerolls());
	state.validate();

	HeroLevelUp levelUp;
	levelUp.player = PlayerColor(0);
	levelUp.heroId = hero->id;
	const SecondarySkill archery(SecondarySkill::decode("new-horizons:archery"));
	ASSERT_GE(archery.getNum(), 0);
	gh.changeSecSkill(hero, archery, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	levelUp.skills = {archery};
	levelUp.perkOfferSeed = 42;
	levelUp.perks = state.prepareOffer([hero](const std::string & id)
	{
		return hero->getPerkSkillRank(id);
	}, levelUp.perkOfferSeed, hero->getPerkOfferWeightContext());
	ASSERT_FALSE(levelUp.perks.empty());

	CHeroLevelUpDialogQuery query(&gh, levelUp, hero);
	EXPECT_TRUE(query.isValidReply(0));
	EXPECT_TRUE(query.isValidReply(1));
	levelUp.perkOfferSeed++;
	CHeroLevelUpDialogQuery wrongSeed(&gh, levelUp, hero);
	EXPECT_FALSE(wrongSeed.isValidReply(1));
	levelUp.perkOfferSeed--;
	levelUp.perks.front().name += " forged";
	CHeroLevelUpDialogQuery forged(&gh, levelUp, hero);
	EXPECT_FALSE(forged.isValidReply(1));
	levelUp.perks = state.prepareOffer([hero](const std::string & id)
	{
		return hero->getPerkSkillRank(id);
	}, levelUp.perkOfferSeed, hero->getPerkOfferWeightContext());

	auto liveQuery = std::make_shared<CHeroLevelUpDialogQuery>(&gh, levelUp, hero);
	gh.queries->addQuery(liveQuery);
	ASSERT_TRUE(gh.queryReply(liveQuery->queryID, 1, PlayerColor(0)));
	EXPECT_EQ(hero->getPerkState().getSelected().size(), 1u);
	EXPECT_EQ(hero->getPerkState().getSelected().front(), levelUp.perks.front().selection);
}

TEST_F(NeutralDwellingBattleQueryTest, heroLevelUpReplicatesPerkChoiceBeforeResolvingQuery)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons module";
	startGame();
	const auto * found = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(found, nullptr);
	auto * hero = gameState()->getHero(found->id);
	ASSERT_NE(hero, nullptr);
	RecordingQueryServer server(gameState());
	CGameHandler gh(server, gameState());

	const std::string skillId = "new-horizons:sorceryMagic";
	const int decoded = SecondarySkill::decode(skillId);
	ASSERT_GE(decoded, 0);
	const SecondarySkill skill(decoded);
	gh.changeSecSkill(hero, skill, 1, ChangeValueMode::ABSOLUTE);
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	state.replaceSelected({});
	state.replaceRules(historicalLevelOffer::beforeRerolls());
	state.validate();

	HeroLevelUp levelUp;
	levelUp.player = PlayerColor(0);
	levelUp.heroId = hero->id;
	levelUp.perkOfferSeed = 0;
	levelUp.perks = state.prepareOffer([hero](const std::string & id)
	{
		return hero->getPerkSkillRank(id);
	}, levelUp.perkOfferSeed, hero->getPerkOfferWeightContext());
	ASSERT_FALSE(levelUp.perks.empty());
	auto liveQuery = std::make_shared<CHeroLevelUpDialogQuery>(&gh, levelUp, hero);
	gh.queries->addQuery(liveQuery);

	ASSERT_TRUE(gh.queryReply(liveQuery->queryID, 0, PlayerColor(0)));
	EXPECT_EQ(server.applied, (std::vector<std::string>{"perk", "resolved"}));
	ASSERT_EQ(hero->getPerkState().getSelected().size(), 1u);
	EXPECT_EQ(hero->getPerkState().getSelected().front(), levelUp.perks.front().selection);
}

#ifdef ENABLE_NULLKILLER2_AI
TEST_F(NewHorizonsPerkAITest, computerPlayerChoosesPerkThroughAuthoritativeLevelUpQuery)
{
	if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
		GTEST_SKIP() << "Requires the New Horizons module";
	startGame();
	auto * hero = findHeroByOwner(PlayerColor(1));
	ASSERT_NE(hero, nullptr);
	const auto owner = hero->getOwner();
	ASSERT_EQ(owner, PlayerColor(1));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler gh(server, gameState());

	const SecondarySkill sorcery(SecondarySkill::decode("new-horizons:sorceryMagic"));
	ASSERT_GE(sorcery.getNum(), 0);
	gh.changeSecSkill(hero, sorcery, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	auto & perkState = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	perkState.replaceSelected({});
	perkState.replaceRules(historicalLevelOffer::perks());
	perkState.validate();
	for(int index = 0; index < LIBRARY->skillh->size(); ++index)
		gh.changeSecSkill(hero, SecondarySkill(index), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);

	const auto initialLevel = hero->level;
	hero->setExperience(LIBRARY->heroh->reqExp(initialLevel + 1), ChangeValueMode::ABSOLUTE);
	gh.levelUpHero(hero);
	const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(gh.queries->topQuery(owner));
	ASSERT_NE(query, nullptr);
	ASSERT_TRUE(query->hlu.skills.empty());
	ASSERT_FALSE(query->hlu.perks.empty());
	gh.onAdvInterfaceReady(owner);
	ASSERT_TRUE(query->prompted);

	const auto transport = std::make_shared<PerkLevelUpLoopback>(gh);
	const auto callback = makeCallback(owner, transport.get());
	const auto ai = AIFactory::createAdventureAI("Nullkiller2");
	transport->ai = ai;
	ai->initGameInterface(std::make_shared<PerkLevelUpEnvironment>(gameState()), callback);
	auto result = transport->completed.get_future();
	ai->heroGotLevel(hero, query->hlu.primskill, query->hlu.skills, query->hlu.perks, query->queryID);
	const auto ready = result.wait_for(std::chrono::seconds(10));
	ASSERT_EQ(ready, std::future_status::ready);
	ai->finish();

	const auto outcome = result.get();
	const auto choice = outcome.choice;
	ASSERT_TRUE(outcome.accepted) << outcome.error;
	ASSERT_GE(choice, static_cast<int>(query->hlu.skills.size()));
	ASSERT_LT(choice, static_cast<int>(query->hlu.skills.size() + query->hlu.perks.size()));
	EXPECT_EQ(hero->level, initialLevel + 1);
	ASSERT_EQ(hero->getPerkState().getSelected().size(), 1u);
	EXPECT_EQ(hero->getPerkState().getSelected().front(),
		query->hlu.perks.at(static_cast<size_t>(choice) - query->hlu.skills.size()).selection);
	EXPECT_FALSE(gh.queries->topQuery(owner));
}

TEST_F(NewHorizonsPerkAITest, rampartAIChoosesActiveFactionPerkThenFactionSkillRank)
{
	startHistoricalR2Game(HeroTypeID(16)); // Retain this actual historical R2 mixed-offer control.
	auto * hero = findHeroByOwner(PlayerColor(1));
	ASSERT_NE(hero, nullptr);
	const auto owner = hero->getOwner();
	ASSERT_EQ(owner, PlayerColor(1));
	ASSERT_EQ(hero->getFactionID(), FactionID::RAMPART);

	const SecondarySkill sylvanLuck(SecondarySkill::decode("new-horizons:sylvanLuck"));
	ASSERT_GE(sylvanLuck.getNum(), 0);
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler gh(server, gameState());

	// Isolate the faction path. The hero keeps only the canonical faction Skill;
	// retain its captured current rules, but remove authored starting selections.
	for(int index = 0; index < LIBRARY->skillh->size(); ++index)
		gh.changeSecSkill(hero, SecondarySkill(index), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	auto & perkState = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	ASSERT_TRUE(newHorizonsHeroes::usesR2PerkOffers(perkState.getRules()));
	perkState.replaceSelected({});
	ASSERT_NO_THROW(perkState.validate());
	ASSERT_TRUE(perkState.getSelected().empty());
	gh.changeSecSkill(hero, sylvanLuck, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(hero->getSecSkillLevel(sylvanLuck), MasteryLevel::BASIC);

	auto answerWithAI = [&](const std::shared_ptr<CHeroLevelUpDialogQuery> & query)
	{
		auto transport = std::make_shared<PerkLevelUpLoopback>(gh);
		const auto callback = makeCallback(owner, transport.get());
		const auto ai = AIFactory::createAdventureAI("Nullkiller2");
		transport->ai = ai;
		ai->initGameInterface(std::make_shared<PerkLevelUpEnvironment>(gameState()), callback);
		auto result = transport->completed.get_future();
		ai->heroGotLevel(hero, query->hlu.primskill, query->hlu.skills, query->hlu.perks, query->queryID);
		const auto ready = result.wait_for(std::chrono::seconds(10));
		ai->finish();
		if(ready != std::future_status::ready)
		{
			ADD_FAILURE() << "Nullkiller did not answer the faction level-up query";
			return PerkLevelUpLoopback::Result{-1, false, "AI query timed out"};
		}
		return result.get();
	};

	// First level-up: the active faction perk is offered and selected. Planned
	// entries must never appear in the server-authored offer.
	hero->setExperience(LIBRARY->heroh->reqExp(hero->level + 1), ChangeValueMode::ABSOLUTE);
	gh.levelUpHero(hero);
	auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(gh.queries->topQuery(owner));
	ASSERT_NE(query, nullptr);
	ASSERT_FALSE(query->hlu.perks.empty());
	for(const auto & candidate : query->hlu.perks)
	{
		const auto definition = newHorizonsHeroes::perkDefinition(hero->getPerkState().getRules(),
			candidate.selection.skillId, candidate.selection.perkId);
		ASSERT_TRUE(definition.has_value());
		EXPECT_EQ(definition->effect["status"].String(), "active");
	}
	gh.onAdvInterfaceReady(owner);
	const auto firstOutcome = answerWithAI(query);
	ASSERT_TRUE(firstOutcome.accepted) << firstOutcome.error;
	ASSERT_GE(firstOutcome.choice, static_cast<int>(query->hlu.skills.size()));
	const auto chosenPerkIndex = static_cast<size_t>(firstOutcome.choice) - query->hlu.skills.size();
	ASSERT_LT(chosenPerkIndex, query->hlu.perks.size());
	const auto & chosenPerk = query->hlu.perks[chosenPerkIndex];
	EXPECT_EQ(chosenPerk.selection.skillId, "new-horizons:sylvanLuck");
	EXPECT_EQ(chosenPerk.requiredRank, 1);
	ASSERT_EQ(hero->getPerkState().getSelected().size(), 1u);
	EXPECT_EQ(hero->getPerkState().getSelected().front(), chosenPerk.selection);
	EXPECT_TRUE(hero->hasActivePerk(chosenPerk.selection.skillId, chosenPerk.selection.perkId));
	const auto firstSelection = chosenPerk.selection;

	// Second level-up: isolate the AI's faction-skill rank decision from the
	// The Warden's (core:ranger) weighted new-skill pool. Sylvan Luck is a positive-weight choice,
	// but its configured weight does not guarantee that a random offer includes
	// it when many other skills are learnable.
	auto skillOfferRules = hero->getPrimaryGrowthRules();
	const auto sylvanLuckId = SecondarySkill::encode(sylvanLuck.getNum());
	ASSERT_GT(newHorizonsHeroes::skillOfferWeight(hero->getPrimaryGrowthRules(), sylvanLuck).value_or(0), 0);
	for(auto & [skillId, weight] : skillOfferRules["skillOfferWeights"].Struct())
		if(skillId != sylvanLuckId && skillId != AUTHORITY_SKILL)
			weight.Integer() = 0;
	hero->replaceCapturedPrimaryGrowthRules(skillOfferRules);
	ASSERT_NO_FATAL_FAILURE(excludeAuthorityFromMap(*gameState(), hero));

	// R2 still offers unselected Basic perks alongside the faction Skill rank-up.
	// The AI must choose the rank rather than fill another Basic slot.
	hero->setExperience(LIBRARY->heroh->reqExp(hero->level + 1), ChangeValueMode::ABSOLUTE);
	gh.levelUpHero(hero);
	query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(gh.queries->topQuery(owner));
	ASSERT_NE(query, nullptr);
	ASSERT_EQ(query->hlu.perks.size(), 2u);
	std::set<std::string> offeredPerks;
	for(const auto & candidate : query->hlu.perks)
	{
		EXPECT_EQ(candidate.selection.skillId, "new-horizons:sylvanLuck");
		EXPECT_EQ(candidate.requiredRank, 1);
		EXPECT_NE(candidate.selection, firstSelection);
		EXPECT_TRUE(offeredPerks.insert(candidate.selection.perkId).second);
		const auto definition = newHorizonsHeroes::perkDefinition(perkState.getRules(),
			candidate.selection.skillId, candidate.selection.perkId);
		ASSERT_TRUE(definition.has_value());
		EXPECT_EQ(definition->effect["status"].String(), "active");
	}
	ASSERT_EQ(query->hlu.skills.size(), 1u);
	const auto skillChoice = std::find(query->hlu.skills.begin(), query->hlu.skills.end(), sylvanLuck);
	ASSERT_NE(skillChoice, query->hlu.skills.end());
	const auto skillIndex = static_cast<int>(std::distance(query->hlu.skills.begin(), skillChoice));
	gh.onAdvInterfaceReady(owner);
	const auto secondOutcome = answerWithAI(query);
	ASSERT_TRUE(secondOutcome.accepted) << secondOutcome.error;
	EXPECT_EQ(secondOutcome.choice, skillIndex);
	EXPECT_EQ(hero->getSecSkillLevel(sylvanLuck), MasteryLevel::ADVANCED);
	ASSERT_EQ(hero->getPerkState().getSelected().size(), 1u);
	EXPECT_EQ(hero->getPerkState().getSelected().front(), firstSelection);
}

TEST_F(NewHorizonsPerkAITest, r2AIChoosesSafeFirstBasicPerkWithoutMatchingRankOffer)
{
	startHistoricalR2Game(HeroTypeID(16));
	auto * hero = findHeroByOwner(PlayerColor(1));
	ASSERT_NE(hero, nullptr);
	GameHandlerTestServer server(gameState(), hero->getOwner());
	CGameHandler gh(server, gameState());
	ASSERT_NO_FATAL_FAILURE(isolatePerkDevelopment(gh, hero));
	const SecondarySkill sylvan(SecondarySkill::decode("new-horizons:sylvanLuck"));
	const SecondarySkill armorer(SecondarySkill::decode("new-horizons:armorer"));
	gh.changeSecSkill(hero, sylvan, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	gh.changeSecSkill(hero, armorer, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	state.select("new-horizons:sylvanLuck", "new-horizons:sylvanLuck.elvenPrecision", 1);
	const auto firstSelection = state.getSelected().front();
	hero->setExperience(LIBRARY->heroh->reqExp(hero->level + 1), ChangeValueMode::ABSOLUTE);
	gh.levelUpHero(hero);
	const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(gh.queries->topQuery(hero->getOwner()));
	ASSERT_NE(query, nullptr);
	ASSERT_TRUE(query->hlu.skills.empty());
	ASSERT_EQ(query->hlu.perks.size(), 2u);
	std::set<std::string> parents;
	for(const auto & candidate : query->hlu.perks)
	{
		EXPECT_EQ(candidate.requiredRank, 1);
		EXPECT_FALSE(state.hasSelection(candidate.selection.skillId, candidate.selection.perkId));
		EXPECT_TRUE(parents.insert(candidate.selection.skillId).second);
	}
	EXPECT_EQ(parents, (std::set<std::string>{"new-horizons:sylvanLuck", "new-horizons:armorer"}));
	gh.onAdvInterfaceReady(hero->getOwner());
	const auto [choice, accepted, error] = answerPerkQuery(gh, hero, query);
	ASSERT_TRUE(accepted) << error;
	ASSERT_GE(choice, 0);
	ASSERT_LT(static_cast<size_t>(choice), query->hlu.perks.size());
	EXPECT_EQ(query->hlu.perks.at(choice).selection.skillId, "new-horizons:armorer");
	ASSERT_EQ(state.getSelected().size(), 2u);
	EXPECT_EQ(state.getSelected().front(), firstSelection);
	EXPECT_EQ(state.getSelected().back(), query->hlu.perks.at(choice).selection);
	EXPECT_FALSE(gh.queries->topQuery(hero->getOwner()));
}

TEST_F(NewHorizonsPerkAITest, r2AITwoBasicSelectionsStillAcceptsAdvancedPerk)
{
	startHistoricalR2Game(HeroTypeID(16));
	auto * hero = findHeroByOwner(PlayerColor(1));
	ASSERT_NE(hero, nullptr);
	GameHandlerTestServer server(gameState(), hero->getOwner());
	CGameHandler gh(server, gameState());
	ASSERT_NO_FATAL_FAILURE(isolatePerkDevelopment(gh, hero));
	const SecondarySkill sylvan(SecondarySkill::decode("new-horizons:sylvanLuck"));
	gh.changeSecSkill(hero, sylvan, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	state.select("new-horizons:sylvanLuck", "new-horizons:sylvanLuck.elvenPrecision", 2);
	state.select("new-horizons:sylvanLuck", "new-horizons:sylvanLuck.forestSFavor", 2);
	const auto initialSelections = state.getSelected();
	hero->setExperience(LIBRARY->heroh->reqExp(hero->level + 1), ChangeValueMode::ABSOLUTE);
	gh.levelUpHero(hero);
	const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(gh.queries->topQuery(hero->getOwner()));
	ASSERT_NE(query, nullptr);
	// Fixed authored server seed, not a search or a real-game chance assertion.
	ASSERT_FALSE(query->prompted);
	query->hlu.perkOfferSeed = 0;
	gh.onAdvInterfaceReady(hero->getOwner());
	ASSERT_TRUE(query->prompted);
	ASSERT_TRUE(query->hlu.skills.empty());
	ASSERT_EQ(query->hlu.perks.size(), 2u);
	for(const auto & candidate : query->hlu.perks)
	{
		EXPECT_EQ(candidate.selection.skillId, "new-horizons:sylvanLuck");
		EXPECT_EQ(candidate.requiredRank, 2);
		EXPECT_FALSE(state.hasSelection(candidate.selection.skillId, candidate.selection.perkId));
	}
	const auto [choice, accepted, error] = answerPerkQuery(gh, hero, query);
	ASSERT_TRUE(accepted) << error;
	ASSERT_GE(choice, 0);
	ASSERT_LT(static_cast<size_t>(choice), query->hlu.perks.size());
	EXPECT_EQ(query->hlu.perks.at(choice).requiredRank, 2);
	ASSERT_EQ(state.getSelected().size(), 3u);
	EXPECT_EQ(state.getSelected().at(0), initialSelections.at(0));
	EXPECT_EQ(state.getSelected().at(1), initialSelections.at(1));
	EXPECT_EQ(state.getSelected().back(), query->hlu.perks.at(choice).selection);
	EXPECT_EQ(hero->getSecSkillLevel(sylvan), MasteryLevel::ADVANCED);
	EXPECT_FALSE(gh.queries->topQuery(hero->getOwner()));
}

TEST_F(NewHorizonsPerkAITest, r2AIOnlyDuplicateTierOfferStillAnswersLegally)
{
	startHistoricalR2Game(HeroTypeID(16));
	auto * hero = findHeroByOwner(PlayerColor(1));
	ASSERT_NE(hero, nullptr);
	GameHandlerTestServer server(gameState(), hero->getOwner());
	CGameHandler gh(server, gameState());
	ASSERT_NO_FATAL_FAILURE(isolatePerkDevelopment(gh, hero));
	const SecondarySkill sylvan(SecondarySkill::decode("new-horizons:sylvanLuck"));
	gh.changeSecSkill(hero, sylvan, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	state.select("new-horizons:sylvanLuck", "new-horizons:sylvanLuck.elvenPrecision", 1);
	const auto firstSelection = state.getSelected().front();
	hero->setExperience(LIBRARY->heroh->reqExp(hero->level + 1), ChangeValueMode::ABSOLUTE);
	gh.levelUpHero(hero);
	const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(gh.queries->topQuery(hero->getOwner()));
	ASSERT_NE(query, nullptr);
	ASSERT_TRUE(query->hlu.skills.empty());
	ASSERT_EQ(query->hlu.perks.size(), 2u);
	for(const auto & candidate : query->hlu.perks)
	{
		EXPECT_EQ(candidate.selection.skillId, "new-horizons:sylvanLuck");
		EXPECT_EQ(candidate.requiredRank, 1);
		EXPECT_FALSE(state.hasSelection(candidate.selection.skillId, candidate.selection.perkId));
	}
	gh.onAdvInterfaceReady(hero->getOwner());
	const auto [choice, accepted, error] = answerPerkQuery(gh, hero, query);
	ASSERT_TRUE(accepted) << error;
	ASSERT_GE(choice, 0);
	ASSERT_LT(static_cast<size_t>(choice), query->hlu.perks.size());
	ASSERT_EQ(state.getSelected().size(), 2u);
	EXPECT_EQ(state.getSelected().front(), firstSelection);
	EXPECT_EQ(state.getSelected().back(), query->hlu.perks.at(choice).selection);
	EXPECT_EQ(hero->getSecSkillLevel(sylvan), MasteryLevel::BASIC);
	EXPECT_FALSE(gh.queries->topQuery(hero->getOwner()));
}

TEST_F(NewHorizonsPerkAITest, strictAICompletesOnePerTierWithSingleParentOffersAndNormalRankQueries)
{
	startGame(HeroTypeID(16));
	auto * hero = findHeroByOwner(PlayerColor(1));
	ASSERT_NE(hero, nullptr);
	GameHandlerTestServer server(gameState(), hero->getOwner());
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(isolatePerkDevelopment(handler, hero));
	ASSERT_TRUE(newHorizonsHeroes::usesStrictPerkProgression(hero->getPerkState().getRules()));
	const std::string skillId = "new-horizons:sylvanLuck";
	const SecondarySkill skill(SecondarySkill::decode(skillId));
	handler.changeSecSkill(hero, skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	// A single eligible parent, not a forced offer. Keep every captured table key.
	auto growth = hero->getPrimaryGrowthRules();
	growth["skillOfferWeights"][skillId].Integer() = 10;
	hero->replaceCapturedPrimaryGrowthRules(growth);
	handler.randomizer->setSeed(17);
	const auto & state = hero->getPerkState();
	for(int step = 0; step < 5; ++step)
	{
		SCOPED_TRACE(step);
		const bool perkStep = step % 2 == 0;
		const auto selectedBefore = state.getSelected();
		const auto levelBefore = hero->level;
		hero->setExperience(LIBRARY->heroh->reqExp(levelBefore + 1), ChangeValueMode::ABSOLUTE);
		handler.levelUpHero(hero);
		const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(handler.queries->topQuery(hero->getOwner()));
		ASSERT_NE(query, nullptr);
		handler.onAdvInterfaceReady(hero->getOwner());
		ASSERT_TRUE(query->prompted);
		if(perkStep)
		{
			ASSERT_TRUE(query->hlu.skills.empty());
			ASSERT_EQ(query->hlu.perks.size(), 1u);
			EXPECT_EQ(query->hlu.perks.front().selection.skillId, skillId);
			EXPECT_EQ(query->hlu.perks.front().requiredRank, step / 2 + 1);
		}
		else
		{
			ASSERT_TRUE(query->hlu.perks.empty());
			ASSERT_EQ(query->hlu.skills, (std::vector<SecondarySkill>{skill}));
		}
		const auto [choice, accepted, error] = answerPerkQuery(handler, hero, query);
		ASSERT_TRUE(accepted) << error;
		EXPECT_EQ(choice, 0);
		EXPECT_EQ(hero->level, levelBefore + 1);
		EXPECT_FALSE(handler.queries->topQuery(hero->getOwner()));
		if(perkStep)
		{
			ASSERT_EQ(state.getSelected().size(), selectedBefore.size() + 1);
			EXPECT_EQ(state.getSelected().back(), query->hlu.perks.front().selection);
		}
		else
		{
			EXPECT_EQ(state.getSelected(), selectedBefore);
			EXPECT_EQ(hero->getSecSkillLevel(skill), step / 2 + 2);
		}
		ASSERT_NO_THROW(state.validate());
	}
	EXPECT_EQ(hero->getSecSkillLevel(skill), MasteryLevel::EXPERT);
	ASSERT_EQ(state.getSelected().size(), 3u);
	std::set<int> tiers;
	for(const auto & selected : state.getSelected())
	{
		const auto definition = newHorizonsHeroes::perkDefinition(state.getRules(), skillId, selected.perkId);
		ASSERT_TRUE(definition);
		EXPECT_TRUE(tiers.insert(newHorizonsHeroes::perkRequiredRank(definition->requiredRank)).second);
	}
	EXPECT_EQ(tiers, (std::set<int>{1, 2, 3}));
}

TEST_F(NewHorizonsPerkAITest, strictAuthoritativeReplyRejectsStaleOccupiedTierWithoutRemovingQuery)
{
	startGame(HeroTypeID(16));
	auto * hero = findHeroByOwner(PlayerColor(1));
	ASSERT_NE(hero, nullptr);
	GameHandlerTestServer server(gameState(), hero->getOwner());
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(isolatePerkDevelopment(handler, hero));
	auto & state = const_cast<newHorizonsHeroes::PerkState &>(hero->getPerkState());
	ASSERT_TRUE(newHorizonsHeroes::usesStrictPerkProgression(state.getRules()));
	const std::string skillId = "new-horizons:sylvanLuck";
	const SecondarySkill skill(SecondarySkill::decode(skillId));
	handler.changeSecSkill(hero, skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	hero->setExperience(LIBRARY->heroh->reqExp(hero->level + 1), ChangeValueMode::ABSOLUTE);
	handler.levelUpHero(hero);
	const auto query = std::dynamic_pointer_cast<CHeroLevelUpDialogQuery>(handler.queries->topQuery(hero->getOwner()));
	ASSERT_NE(query, nullptr);
	handler.onAdvInterfaceReady(hero->getOwner());
	ASSERT_TRUE(query->hlu.skills.empty());
	ASSERT_EQ(query->hlu.perks.size(), 1u);
	const auto offered = query->hlu.perks.front().selection;
	// Model another authoritative source granting a different Basic after prompt.
	// The stale request must not acquire a second Basic, even though its index is valid.
	const auto options = newHorizonsHeroes::perkOptions(state.getRules(), skillId);
	const auto alternative = std::find_if(options.begin(), options.end(), [&](const auto & option)
	{
		return newHorizonsHeroes::perkRequiredRank(option.requiredRank) == 1
			&& option.effect["status"].String() == "active" && option.id != offered.perkId;
	});
	ASSERT_NE(alternative, options.end());
	state.select(skillId, alternative->id, 1);
	const auto before = state.toJson();
	EXPECT_FALSE(query->isValidReply(0));
	EXPECT_FALSE(handler.queryReply(query->queryID, 0, hero->getOwner()));
	EXPECT_EQ(handler.queries->topQuery(hero->getOwner()), query);
	EXPECT_EQ(state.toJson(), before);
	EXPECT_FALSE(state.hasSelection(skillId, offered.perkId));
	ASSERT_NO_THROW(state.validate());
}

TEST_F(NewHorizonsPerkAIJourneyTest, SolmyrRatioOneSeed17LevelsOneThroughTwenty)
{
	runJourney("core:solmyr", "core:wizard", 1.0);
}

TEST_F(NewHorizonsPerkAIJourneyTest, SolmyrRatioOnePointFiveSeed17LevelsOneThroughTwenty)
{
	runJourney("core:solmyr", "core:wizard", 1.5);
}

TEST_F(NewHorizonsPerkAIJourneyTest, SolmyrRatioTwoSeed17LevelsOneThroughTwenty)
{
	runJourney("core:solmyr", "core:wizard", 2.0);
}

TEST_F(NewHorizonsPerkAIJourneyTest, SolmyrRatioThreeSeed17LevelsOneThroughTwenty)
{
	runJourney("core:solmyr", "core:wizard", 3.0);
}

TEST_F(NewHorizonsPerkAIJourneyTest, ChristianRatioOneSeed17LevelsOneThroughTwenty)
{
	runJourney("core:christian", "core:knight", 1.0);
}

TEST_F(NewHorizonsPerkAIJourneyTest, ChristianRatioOnePointFiveSeed17LevelsOneThroughTwenty)
{
	runJourney("core:christian", "core:knight", 1.5);
}

TEST_F(NewHorizonsPerkAIJourneyTest, ChristianRatioTwoSeed17LevelsOneThroughTwenty)
{
	runJourney("core:christian", "core:knight", 2.0);
}

TEST_F(NewHorizonsPerkAIJourneyTest, ChristianRatioThreeSeed17LevelsOneThroughTwenty)
{
	runJourney("core:christian", "core:knight", 3.0);
}
#endif

TEST_F(QueriesProcessorTest, popIfTop_removesTopQuery)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto query = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);

	queries.addQuery(query);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), query);
	EXPECT_EQ(queries.countQuery(query), 1);

	queries.popIfTop(query);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), nullptr);
	EXPECT_EQ(queries.countQuery(query), 0);
}

TEST_F(QueriesProcessorTest, popIfTop_doesNothingWhenQueryIsNotPresent)
{
	auto addedQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);
	auto missingQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	queries.addQuery(addedQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), addedQuery);
	EXPECT_EQ(queries.countQuery(addedQuery), 1);
	EXPECT_EQ(queries.countQuery(missingQuery), 0);

	queries.popIfTop(missingQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), addedQuery);
	EXPECT_EQ(queries.countQuery(addedQuery), 1);
	EXPECT_EQ(queries.countQuery(missingQuery), 0);
}

TEST_F(QueriesProcessorTest, popIfTop_skipsWhenNestedQueryIsAbove_andLaterSucceedsAfterUnwind)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto movementQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);
	auto visitQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	queries.addQuery(movementQuery);
	queries.addQuery(visitQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), visitQuery);
	EXPECT_EQ(queries.countQuery(movementQuery), 1);
	EXPECT_EQ(queries.countQuery(visitQuery), 1);

	queries.popIfTop(movementQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), visitQuery);
	EXPECT_EQ(queries.countQuery(movementQuery), 1);
	EXPECT_EQ(queries.countQuery(visitQuery), 1);

	queries.popIfTop(visitQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), movementQuery);
	EXPECT_EQ(queries.countQuery(movementQuery), 1);
	EXPECT_EQ(queries.countQuery(visitQuery), 0);

	queries.popIfTop(movementQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), nullptr);
	EXPECT_EQ(queries.countQuery(movementQuery), 0);
	EXPECT_EQ(queries.countQuery(visitQuery), 0);
}

TEST_F(QueriesProcessorTest, popIfTop_exposesQueryBelowWithRemovedQueryAsArgument)
{
	auto bottomQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);
	auto topQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	queries.addQuery(bottomQuery);
	queries.addQuery(topQuery);

	queries.popIfTop(topQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), bottomQuery);

	EXPECT_EQ(bottomQuery->events, std::vector<QueryEvent>({
		QueryEvent::OnAdding,
		QueryEvent::OnAdded,
		QueryEvent::OnExposure
	}));

	EXPECT_EQ(bottomQuery->onAddingCalls, std::vector<PlayerColor>({PlayerColor(1)}));
	EXPECT_EQ(bottomQuery->onAddedCalls, std::vector<PlayerColor>({PlayerColor(1)}));
	EXPECT_TRUE(bottomQuery->onRemovalCalls.empty());

	ASSERT_EQ(bottomQuery->exposureArgs.size(), 1);
	EXPECT_EQ(bottomQuery->exposureArgs[0], topQuery);

	EXPECT_EQ(topQuery->events, std::vector<QueryEvent>({
		QueryEvent::OnAdding,
		QueryEvent::OnAdded,
		QueryEvent::OnRemoval
	}));
}

TEST_F(QueriesProcessorTest, popIfTop_allowsExposedQueryToPopItself)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto bottomQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);
	auto topQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	bottomQuery->popOnExposure = true;

	queries.addQuery(bottomQuery);
	queries.addQuery(topQuery);

	queries.popIfTop(topQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), nullptr);
	EXPECT_EQ(queries.countQuery(bottomQuery), 0);
	EXPECT_EQ(queries.countQuery(topQuery), 0);

	EXPECT_EQ(bottomQuery->events, std::vector<QueryEvent>({
		QueryEvent::OnAdding,
		QueryEvent::OnAdded,
		QueryEvent::OnExposure,
		QueryEvent::OnRemoval
	}));

	ASSERT_EQ(bottomQuery->exposureArgs.size(), 1);
	EXPECT_EQ(bottomQuery->exposureArgs[0], topQuery);

	EXPECT_EQ(bottomQuery->onRemovalCalls, std::vector<PlayerColor>({PlayerColor(1)}));

	EXPECT_EQ(topQuery->events, std::vector<QueryEvent>({
		QueryEvent::OnAdding,
		QueryEvent::OnAdded,
		QueryEvent::OnRemoval
	}));
}

TEST_F(QueriesProcessorTest, popIfTop_removesMultiPlayerQueryOnlyWhereItIsTop)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto sharedQuery = std::make_shared<TestQuery>(
		&gh,
		std::initializer_list<PlayerColor>{PlayerColor(0), PlayerColor(1)},
		QueryType::Generic);

	auto blueTopQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	queries.addQuery(sharedQuery);
	queries.addQuery(blueTopQuery);

	queries.popIfTop(sharedQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(0)), nullptr);
	EXPECT_EQ(queries.topQuery(PlayerColor(1)), blueTopQuery);
	EXPECT_EQ(queries.countQuery(sharedQuery), 1);
	EXPECT_EQ(queries.countQuery(blueTopQuery), 1);

	EXPECT_EQ(sharedQuery->onRemovalCalls, std::vector<PlayerColor>({PlayerColor(0)}));
}

TEST_F(QueriesProcessorTest, popIfTop_removesMultiPlayerQueryAfterItBecomesTopAgain)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto sharedQuery = std::make_shared<TestQuery>(
		&gh,
		std::initializer_list<PlayerColor>{PlayerColor(0), PlayerColor(1)},
		QueryType::Generic);

	auto blueTopQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	queries.addQuery(sharedQuery);
	queries.addQuery(blueTopQuery);

	queries.popIfTop(sharedQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(0)), nullptr);
	EXPECT_EQ(queries.topQuery(PlayerColor(1)), blueTopQuery);
	EXPECT_EQ(queries.countQuery(sharedQuery), 1);

	queries.popIfTop(blueTopQuery);

	ASSERT_EQ(sharedQuery->exposureArgs.size(), 1);
	EXPECT_EQ(sharedQuery->exposureArgs[0], blueTopQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), sharedQuery);
	EXPECT_EQ(queries.countQuery(blueTopQuery), 0);
	EXPECT_EQ(queries.countQuery(sharedQuery), 1);

	queries.popIfTop(sharedQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(0)), nullptr);
	EXPECT_EQ(queries.topQuery(PlayerColor(1)), nullptr);
	EXPECT_EQ(queries.countQuery(sharedQuery), 0);

	EXPECT_EQ(sharedQuery->onRemovalCalls, std::vector<PlayerColor>({
		PlayerColor(0),
		PlayerColor(1)
	}));
}

TEST_F(QueriesProcessorTest, popQuery_removesMultiPlayerQueryOnlyWhereItIsTop)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto sharedQuery = std::make_shared<TestQuery>(
		&gh,
		std::initializer_list<PlayerColor>{PlayerColor(0), PlayerColor(1)},
		QueryType::Generic);

	auto blueTopQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	queries.addQuery(sharedQuery);
	queries.addQuery(blueTopQuery);

	queries.popQuery(*sharedQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(0)), nullptr);
	EXPECT_EQ(queries.topQuery(PlayerColor(1)), blueTopQuery);
	EXPECT_EQ(queries.countQuery(sharedQuery), 1);
	EXPECT_EQ(sharedQuery->onRemovalCalls, std::vector<PlayerColor>({PlayerColor(0)}));
}

TEST_F(QueriesProcessorTest, popQuery_removesRemainingMultiPlayerQueryAfterItBecomesTop)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto sharedQuery = std::make_shared<TestQuery>(
		&gh,
		std::initializer_list<PlayerColor>{PlayerColor(0), PlayerColor(1)},
		QueryType::Generic);

	auto blueTopQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	queries.addQuery(sharedQuery);
	queries.addQuery(blueTopQuery);

	queries.popQuery(*sharedQuery);
	queries.popIfTop(blueTopQuery);
	queries.popQuery(*sharedQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(0)), nullptr);
	EXPECT_EQ(queries.topQuery(PlayerColor(1)), nullptr);
	EXPECT_EQ(queries.countQuery(sharedQuery), 0);
	EXPECT_EQ(sharedQuery->onRemovalCalls, std::vector<PlayerColor>({
		PlayerColor(0),
		PlayerColor(1)
	}));
}

TEST_F(QueriesProcessorTest, popIfTop_callsRemovalBeforeExposure)
{
	std::vector<RecordedEvent> eventLog;

	auto bottomQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);
	auto topQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	bottomQuery->sharedEventLog = &eventLog;
	topQuery->sharedEventLog = &eventLog;

	queries.addQuery(bottomQuery);
	queries.addQuery(topQuery);

	eventLog.clear();

	queries.popIfTop(topQuery);

	ASSERT_EQ(eventLog.size(), 2);
	EXPECT_EQ(eventLog[0].query, topQuery.get());
	EXPECT_EQ(eventLog[0].event, QueryEvent::OnRemoval);
	EXPECT_EQ(eventLog[1].query, bottomQuery.get());
	EXPECT_EQ(eventLog[1].event, QueryEvent::OnExposure);
}

TEST_F(QueriesProcessorTest, popQuery_callsRemovalBeforeExposure)
{
	std::vector<RecordedEvent> eventLog;

	auto bottomQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);
	auto topQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);

	bottomQuery->sharedEventLog = &eventLog;
	topQuery->sharedEventLog = &eventLog;

	queries.addQuery(bottomQuery);
	queries.addQuery(topQuery);

	eventLog.clear();

	queries.popQuery(*topQuery);

	ASSERT_EQ(eventLog.size(), 2);
	EXPECT_EQ(eventLog[0].query, topQuery.get());
	EXPECT_EQ(eventLog[0].event, QueryEvent::OnRemoval);
	EXPECT_EQ(eventLog[1].query, bottomQuery.get());
	EXPECT_EQ(eventLog[1].event, QueryEvent::OnExposure);
}

TEST_F(QueriesProcessorTest, popIfTop_skipsExposureWhenRemovalAddsNewTopQuery)
{
	auto bottomQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);
	auto topQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::MapObjectVisit);
	auto replacementQuery = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::Generic);

	topQuery->addReplacementOnRemoval = true;
	topQuery->replacementQuery = replacementQuery;

	queries.addQuery(bottomQuery);
	queries.addQuery(topQuery);

	queries.popIfTop(topQuery);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), replacementQuery);
	EXPECT_EQ(queries.countQuery(bottomQuery), 1);
	EXPECT_EQ(queries.countQuery(topQuery), 0);
	EXPECT_EQ(queries.countQuery(replacementQuery), 1);

	EXPECT_EQ(bottomQuery->events, std::vector<QueryEvent>({
		QueryEvent::OnAdding,
		QueryEvent::OnAdded
	}));
	EXPECT_TRUE(bottomQuery->exposureArgs.empty());

	EXPECT_EQ(topQuery->events, std::vector<QueryEvent>({
		QueryEvent::OnAdding,
		QueryEvent::OnAdded,
		QueryEvent::OnRemoval
	}));

	EXPECT_EQ(replacementQuery->events, std::vector<QueryEvent>({
		QueryEvent::OnAdding,
		QueryEvent::OnAdded
	}));
}

TEST_F(QueriesProcessorTest, addQuery_addsSameQueryForAllAffectedPlayers)
{
	auto query = std::make_shared<TestQuery>(&gh, std::initializer_list<PlayerColor>{PlayerColor(0), PlayerColor(1)}, QueryType::Generic);

	queries.addQuery(query);

	EXPECT_EQ(queries.topQuery(PlayerColor(0)), query);
	EXPECT_EQ(queries.topQuery(PlayerColor(1)), query);
	EXPECT_EQ(queries.countQuery(query), 2);

	EXPECT_EQ(query->events, std::vector<QueryEvent>({
	QueryEvent::OnAdding,
	QueryEvent::OnAdded,
	QueryEvent::OnAdding,
	QueryEvent::OnAdded
	}));

	EXPECT_EQ(query->onAddingCalls, std::vector<PlayerColor>({PlayerColor(0), PlayerColor(1)}));
	EXPECT_EQ(query->onAddedCalls, std::vector<PlayerColor>({PlayerColor(0), PlayerColor(1)}));
	EXPECT_TRUE(query->onRemovalCalls.empty());
	EXPECT_TRUE(query->exposureArgs.empty());
}

TEST_F(QueriesProcessorTest, addQuery_skipsDuplicateBackWithoutRepeatingOnAdded)
{
	auto query = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);

	queries.addQuery(query);
	queries.addQuery(query);

	EXPECT_EQ(queries.topQuery(PlayerColor(1)), query);
	EXPECT_EQ(queries.countQuery(query), 1);

	EXPECT_EQ(query->events, std::vector<QueryEvent>({
		QueryEvent::OnAdding,
		QueryEvent::OnAdded
	}));

	EXPECT_EQ(query->onAddingCalls, std::vector<PlayerColor>({PlayerColor(1)}));
	EXPECT_EQ(query->onAddedCalls, std::vector<PlayerColor>({PlayerColor(1)}));
}

TEST_F(QueriesProcessorTest, getQuery_returnsNullForUnknownQueryId)
{
	auto query = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);

	queries.addQuery(query);

	EXPECT_EQ(queries.getQuery(QueryID(query->queryID.getNum() + 1)), nullptr);
}

TEST_F(QueriesProcessorTest, getQuery_returnsAddedQueryAndNullAfterRemoval)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto query = std::make_shared<TestQuery>(&gh, PlayerColor(1), QueryType::HeroMovement);

	queries.addQuery(query);

	EXPECT_EQ(queries.getQuery(query->queryID), query);

	queries.popIfTop(query);

	EXPECT_EQ(queries.getQuery(query->queryID), nullptr);
}

TEST_F(QueriesProcessorTest, countQuery_returnsZeroForNullptr)
{
	EXPECT_EQ(queries.countQuery(nullptr), 0);
}

TEST_F(QueriesProcessorTest, foreignPlayerCannotPreseedReplyOnAnotherPlayersNonTopQuery)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	std::optional<int32_t> captured;
	auto ownTop = std::make_shared<CGenericQuery>(&gh, PlayerColor(0), [](std::optional<int32_t>) {});
	auto foreign = std::make_shared<CGenericQuery>(&gh, PlayerColor(1), [&](std::optional<int32_t> reply)
	{
		captured = reply;
	});
	queries.addQuery(ownTop);
	queries.addQuery(foreign);

	EXPECT_FALSE(gh.queryReply(foreign->queryID, 7, PlayerColor(0)));
	queries.popQuery(foreign);
	EXPECT_FALSE(captured.has_value());
}

TEST_F(QueriesProcessorTest, necromancyReplyCanBeDeferredUntilItsQueryIsExposed)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto firstChoice = CreatureID(1);
	const auto secondChoice = CreatureID(2);
	std::optional<CreatureID> selected;
	int callbackCount = 0;
	auto necromancy = std::make_shared<CNecromancyQuery>(&gh, PlayerColor(0),
		std::vector<CreatureID>{firstChoice, secondChoice}, [&](std::optional<CreatureID> choice)
		{
			++callbackCount;
			selected = choice;
		});
	auto blocker = std::make_shared<CGenericQuery>(&gh, PlayerColor(0), [](std::optional<int32_t>) {});
	queries.addQuery(necromancy);
	queries.addQuery(blocker);

	EXPECT_TRUE(gh.queryReply(necromancy->queryID, 2, PlayerColor(0)));
	EXPECT_EQ(queries.topQuery(PlayerColor(0)), blocker);
	EXPECT_EQ(queries.getQuery(necromancy->queryID), necromancy);
	EXPECT_EQ(callbackCount, 0);
	EXPECT_FALSE(selected.has_value());

	ASSERT_TRUE(gh.queryReply(blocker->queryID, 1, PlayerColor(0)));
	EXPECT_EQ(queries.getQuery(necromancy->queryID), nullptr);
	EXPECT_EQ(callbackCount, 1);
	EXPECT_EQ(selected, secondChoice);

	queries.popQuery(necromancy);
	EXPECT_EQ(callbackCount, 1);
}

TEST_F(QueriesProcessorTest, invalidBuriedNecromancyReplyDoesNotCompleteOnExposure)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	int callbackCount = 0;
	auto necromancy = std::make_shared<CNecromancyQuery>(&gh, PlayerColor(0),
		std::vector<CreatureID>{CreatureID(1), CreatureID(2)}, [&](std::optional<CreatureID>)
		{
			++callbackCount;
		});
	auto blocker = std::make_shared<CGenericQuery>(&gh, PlayerColor(0), [](std::optional<int32_t>) {});
	queries.addQuery(necromancy);
	queries.addQuery(blocker);

	EXPECT_FALSE(gh.queryReply(necromancy->queryID, 3, PlayerColor(0)));
	EXPECT_EQ(queries.topQuery(PlayerColor(0)), blocker);
	ASSERT_TRUE(gh.queryReply(blocker->queryID, 1, PlayerColor(0)));
	EXPECT_EQ(queries.topQuery(PlayerColor(0)), necromancy);
	EXPECT_EQ(queries.getQuery(necromancy->queryID), necromancy);
	EXPECT_EQ(callbackCount, 0);

	queries.popQuery(necromancy);
	EXPECT_EQ(callbackCount, 0);
}

TEST_F(QueriesProcessorTest, foreignPlayerCannotPreseedNecromancyAndOtherBuriedRepliesKeepLegacyBehavior)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	int necromancyCallbackCount = 0;
	auto necromancy = std::make_shared<CNecromancyQuery>(&gh, PlayerColor(0),
		std::vector<CreatureID>{CreatureID(1), CreatureID(2)}, [&](std::optional<CreatureID>)
		{
			++necromancyCallbackCount;
		});
	auto playerZeroBlocker = std::make_shared<CGenericQuery>(&gh, PlayerColor(0), [](std::optional<int32_t>) {});
	std::optional<int32_t> foreignReply;
	auto playerOneTop = std::make_shared<CGenericQuery>(&gh, PlayerColor(1), [&](std::optional<int32_t> reply)
		{
			foreignReply = reply;
		});
	queries.addQuery(necromancy);
	queries.addQuery(playerZeroBlocker);
	queries.addQuery(playerOneTop);

	EXPECT_FALSE(gh.queryReply(necromancy->queryID, 2, PlayerColor(1)));
	EXPECT_EQ(queries.topQuery(PlayerColor(1)), playerOneTop);
	EXPECT_TRUE(gh.queryReply(playerOneTop->queryID, 1, PlayerColor(1)));
	EXPECT_EQ(foreignReply, 1);
	ASSERT_TRUE(gh.queryReply(playerZeroBlocker->queryID, 1, PlayerColor(0)));
	EXPECT_EQ(queries.topQuery(PlayerColor(0)), necromancy);
	EXPECT_EQ(necromancyCallbackCount, 0);
	queries.popQuery(necromancy);
	EXPECT_EQ(necromancyCallbackCount, 0);

	std::optional<int32_t> genericReply;
	auto buriedGeneric = std::make_shared<CGenericQuery>(&gh, PlayerColor(0), [&](std::optional<int32_t> reply)
		{
			genericReply = reply;
		});
	auto genericBlocker = std::make_shared<CGenericQuery>(&gh, PlayerColor(0), [](std::optional<int32_t>) {});
	queries.addQuery(buriedGeneric);
	queries.addQuery(genericBlocker);
	EXPECT_FALSE(gh.queryReply(buriedGeneric->queryID, 7, PlayerColor(0)));
	ASSERT_TRUE(gh.queryReply(genericBlocker->queryID, 1, PlayerColor(0)));
	EXPECT_EQ(queries.topQuery(PlayerColor(0)), buriedGeneric);
	queries.popQuery(buriedGeneric);
	EXPECT_EQ(genericReply, 7);
}
