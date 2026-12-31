/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../HeroLevelUpTestReplies.h"
#include "../../mock/GameHandlerTestServer.h"
#include "../../../AI/ChampionClassChoice.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/campaign/CampaignState.h"
#include "../../../lib/entities/hero/CHeroClass.h"
#include "../../../lib/entities/hero/CHeroClassHandler.h"
#include "../../../lib/entities/hero/CHeroHandler.h"
#include "../../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../../lib/entities/hero/NewHorizonsPerkOperation.h"
#include "../../../lib/gameState/InfoAboutArmy.h"
#include "../../../lib/gameState/TavernHeroesPool.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../lib/texts/CGeneralTextHandler.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../server/TurnTimerHandler.h"
#include "../../../server/processors/HeroPoolProcessor.h"
#include "../../../server/processors/PlayerMessageProcessor.h"
#include "../../../server/processors/TurnOrderProcessor.h"
#include "../../../server/queries/BattleQueries.h"

// The choices of gained levels wait on the hero: docs/developers/Serialization.md, format 1214.

namespace
{
using namespace newHorizonsHeroes;
constexpr PlayerColor OWNER(0);
constexpr PlayerColor OTHER(1);
constexpr auto LEARNING_ID = "new-horizons:learning";

/// Counts what a player would see as a refused command.
class CountingServer final : public RecordingGameServer
{
public:
	int refused = 0;
	int accepted = 0;
	void sendPack(CPackForClient & pack, GameConnectionID) override
	{
		if(const auto * applied = dynamic_cast<const PackageApplied *>(&pack))
			++(applied->result ? accepted : refused);
	}
};

class PendingHeroChoiceTest : public HeroCommandFixture
{
protected:
	CountingServer counting;
	CGHeroInstance * hero = nullptr;

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}
	void prepare(const std::function<void(TinyH3M::TinyH3MBuilder &)> & extend = {})
	{
		TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
		map.size(36, false).playerActive(OWNER).playerActive(OTHER)
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), OWNER).heroGarrison({{CreatureID(0), 20}})
			.hero({8, 5, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), OTHER).heroGarrison({{CreatureID(0), 1}});
		if(extend)
			extend(map);
		startWithMap(std::move(map));
		attackerSideHero = hero = findHeroAt({5, 5, 0});
		defenderSideHero = findHeroAt({8, 5, 0});
		ASSERT_TRUE(hero && defenderSideHero);
		ASSERT_TRUE(usesFourOfferProgression(hero->getPerkState().getRules()));
		counting.gameState = gameState();
		gameHandler = makeHandler(counting, gameState());
		ASSERT_TRUE(hero->getChoices().empty());
	}
	static std::shared_ptr<CGameHandler> makeHandler(IGameServer & where, const std::shared_ptr<CGameState> & state)
	{
		auto result = std::make_shared<CGameHandler>(where, state);
		result->randomizer->setSeed(seed);
		result->onAdvInterfaceReady(OWNER);
		result->onAdvInterfaceReady(OTHER);
		return result;
	}
	static void gainLevels(CGameHandler & handler, const CGHeroInstance * who, int levels)
	{
		handler.giveExperience(who, LIBRARY->heroh->reqExp(who->level + levels) - who->exp);
	}
	static int skillRanks(const CGHeroInstance & who)
	{
		int total = 0;
		for(const auto & [skill, rank] : who.secSkills)
			total += rank;
		return total + static_cast<int>(who.getPerkState().getSelected().size());
	}
	/// A command as the client sends it, so that a refusal is counted.
	bool send(CGameHandler & handler, const HeroChoiceReply & reply)
	{
		const int before = counting.accepted;
		auto pack = reply;
		pack.requestID = 1;
		handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, pack);
		return counting.accepted > before;
	}
	void openBattle()
	{
		startBattle();
		beginCombat();
		gameHandler->queries->addQuery(std::make_shared<CBattleQuery>(gameHandler.get(), battle()));
	}
	/// Answers the results dialogs; 1 fights the battle again.
	void leaveResults(int answer)
	{
		for(const auto player : {OWNER, OTHER})
			if(const auto dialog = gameHandler->queries->topQuery(player); dialog && dialog->getType() == QueryType::BattleDialog)
				ASSERT_TRUE(gameHandler->queryReply(dialog->queryID, answer, player));
	}
	struct Loaded
	{
		std::shared_ptr<CGameState> world;
		std::unique_ptr<GameHandlerTestServer> server;
		std::shared_ptr<CGameHandler> handler;
		CGHeroInstance * hero = nullptr;
	};
	Loaded reload(const CGameHandler & source) const
	{
		CMemorySerializer memory;
		memory.oser & *gameState();
		memory.oser & const_cast<CGameHandler &>(source);
		Loaded result;
		result.world = std::make_shared<CGameState>();
		result.world->preInit(LIBRARY);
		result.server = std::make_unique<GameHandlerTestServer>(result.world, OWNER);
		result.handler = std::make_shared<CGameHandler>(*result.server, result.world);
		memory.iser.cb = result.world.get();
		memory.iser.loadingGamestate = true;
		memory.iser & *result.world;
		memory.iser & *result.handler;
		result.hero = result.world->getHero(hero->id);
		return result;
	}
};
}

TEST_F(PendingHeroChoiceTest, SeveralLevelsApplyAtOnceAndTheirChoicesWaitOldestFirst)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto before = hero->getPrimaryGrowthView()->base;
	gainLevels(*gameHandler, hero, 3);
	EXPECT_EQ(hero->level, 4);
	EXPECT_FALSE(gameHandler->queries->topQuery(OWNER)) << "no level asks a query";
	const auto & choices = hero->getChoices();
	EXPECT_EQ(choices.count(), 3u);
	ASSERT_TRUE(choices.current);
	ASSERT_EQ(choices.levels.size(), 2u);
	auto expected = before;
	for(const auto * gained : {&choices.current->gained, &choices.levels[0], &choices.levels[1]})
		for(size_t i = 0; i < expected.size(); ++i)
			expected[i] += gained->gains[i];
	EXPECT_EQ(hero->getPrimaryGrowthView()->base, expected) << "every level's attributes are applied already";

	for(int level = 2; level <= 4; ++level)
	{
		const auto choice = openLevelUp(*gameHandler, OWNER);
		ASSERT_TRUE(choice);
		EXPECT_EQ(choice->hlu.reachedLevel, level);
		const int ranks = skillRanks(*hero);
		ASSERT_TRUE(answerOrdinaryLevelUp(*gameHandler, OWNER));
		EXPECT_EQ(skillRanks(*hero), ranks + 1) << "each level is worth one rank or one perk";
		EXPECT_EQ(choices.count(), static_cast<size_t>(4 - level));
	}
	EXPECT_TRUE(choices.empty());
	EXPECT_EQ(hero->level, 4);
	EXPECT_EQ(hero->getPrimaryGrowthView()->base, expected) << "the choices add no second growth";
}

TEST_F(PendingHeroChoiceTest, OffersDependOnTheLevelAndNotOnWhenTheyAreOpened)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 4);
	const auto saved = hero->getChoices();
	auto later = reload(*gameHandler);
	ASSERT_TRUE(later.hero);
	EXPECT_EQ(later.hero->getChoices(), saved) << "loading changes no pending choice";

	// The other world waits: it looks at the choice, puts it off, draws for other things and loads again.
	later.handler->onAdvInterfaceReady(OWNER);
	ASSERT_TRUE(later.handler->heroChoiceReply(choiceReply(*openChoice(later.hero), std::nullopt)));
	later.world->day += 9;
	for(int i = 0; i < 17; ++i)
		later.handler->randomizer->getDefault().nextInt();
	for(int i = 0; i < 5; ++i)
	{
		later.handler->randomizer->rollSecondarySkills(later.hero);
		later.handler->randomizer->rollPrimarySkillsForLevelup(later.hero);
	}
	EXPECT_TRUE(later.hero->getChoices().current->postponed);

	for(int level = 2; level <= 5; ++level)
	{
		SCOPED_TRACE(level);
		const auto now = openChoice(hero);
		const auto then = openChoice(later.hero);
		ASSERT_TRUE(now && then);
		EXPECT_EQ(now->hlu.reachedLevel, level);
		EXPECT_EQ(now->hlu.fourOffers, then->hlu.fourOffers);
		EXPECT_EQ(now->hlu.primaryGains, then->hlu.primaryGains);
		const auto reply = ordinaryLevelUpReply(*now, *gameState());
		ASSERT_TRUE(reply);
		ASSERT_TRUE(answerChoice(*gameHandler, now, *reply));
		ASSERT_TRUE(answerChoice(*later.handler, then, *reply));
	}
	EXPECT_EQ(hero->secSkills, later.hero->secSkills);
	EXPECT_EQ(hero->getPerkState().getSelected(), later.hero->getPerkState().getSelected());
}

TEST_F(PendingHeroChoiceTest, OneSaveOffersTheSameWhateverIsDoneBeforeTheFirstLevel)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_EQ(hero->level, 1);
	auto straight = reload(*gameHandler);
	auto busy = reload(*gameHandler);
	ASSERT_TRUE(straight.hero && busy.hero);
	straight.handler->onAdvInterfaceReady(OWNER);
	busy.handler->onAdvInterfaceReady(OWNER);
	gainLevels(*straight.handler, straight.hero, 3);

	// The player loads the same save, does other things first and only then gains the levels.
	busy.world->day += 3;
	for(int i = 0; i < 17; ++i)
		busy.handler->randomizer->getDefault().nextInt();
	busy.handler->randomizer->rollGoodMorale(busy.hero->id, 1);
	gainLevels(*busy.handler, busy.world->getHero(defenderSideHero->id), 2);
	gainLevels(*busy.handler, busy.hero, 1);
	busy.handler->randomizer->getDefault().nextInt();
	gainLevels(*busy.handler, busy.hero, 2);

	const auto & expected = straight.hero->getChoices();
	const auto & actual = busy.hero->getChoices();
	ASSERT_TRUE(expected.current && actual.current);
	EXPECT_EQ(actual.current->gained.offerSeed, expected.current->gained.offerSeed);
	EXPECT_EQ(actual.levels, expected.levels);
	for(int level = 2; level <= 4; ++level)
	{
		SCOPED_TRACE(level);
		const auto first = openChoice(straight.hero);
		const auto second = openChoice(busy.hero);
		ASSERT_TRUE(first && second);
		EXPECT_EQ(second->hlu.fourOffers, first->hlu.fourOffers);
		const auto reply = ordinaryLevelUpReply(*first, *straight.world);
		ASSERT_TRUE(reply);
		ASSERT_TRUE(answerChoice(*straight.handler, first, *reply));
		ASSERT_TRUE(answerChoice(*busy.handler, second, *reply));
	}
}

TEST_F(PendingHeroChoiceTest, PostponingBelongsToOneChoiceAndIsSaved)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 2);
	const auto first = openChoice(hero);
	ASSERT_TRUE(first);
	EXPECT_FALSE(hero->getChoices().current->postponed);
	ASSERT_TRUE(send(*gameHandler, choiceReply(*first, std::nullopt)));
	ASSERT_TRUE(send(*gameHandler, choiceReply(*first, std::nullopt))) << "closing the reopened window is no error";
	EXPECT_EQ(hero->getChoices().count(), 2u);
	EXPECT_TRUE(hero->getChoices().current->postponed);
	EXPECT_EQ(openChoice(hero)->hlu.fourOffers, first->hlu.fourOffers);
	const auto loaded = reload(*gameHandler);
	EXPECT_TRUE(loaded.hero->getChoices().current->postponed) << "loading does not show the window again";
	ASSERT_TRUE(answerOrdinaryLevelUp(*gameHandler, OWNER));
	ASSERT_TRUE(hero->getChoices().current);
	EXPECT_FALSE(hero->getChoices().current->postponed) << "the next level was never shown";
	EXPECT_EQ(counting.refused, 0);
}

TEST_F(PendingHeroChoiceTest, RefusesAnotherPlayersHeroAnUnofferedOptionAndAChoiceThatIsNotFirst)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 2);
	const auto choice = openChoice(hero);
	ASSERT_TRUE(choice);
	const auto before = hero->getChoices();
	const auto skills = hero->secSkills;
	const auto perks = hero->getPerkState().getSelected();
	const auto refused = [&](const std::function<void(HeroChoiceReply &)> & change)
	{
		auto reply = choiceReply(*choice, *ordinaryLevelUpReply(*choice, *gameState()));
		change(reply);
		const bool result = gameHandler->heroChoiceReply(reply);
		return !result && hero->getChoices() == before && hero->secSkills == skills
			&& hero->getPerkState().getSelected() == perks;
	};
	EXPECT_TRUE(refused([](HeroChoiceReply & reply) { reply.player = OTHER; }));
	EXPECT_TRUE(refused([&](HeroChoiceReply & reply) { reply.hero = defenderSideHero->id; }));
	EXPECT_TRUE(refused([](HeroChoiceReply & reply) { reply.hero = ObjectInstanceID::NONE; }));
	EXPECT_TRUE(refused([](HeroChoiceReply & reply) { reply.id = QueryID::NONE; }));
	EXPECT_TRUE(refused([](HeroChoiceReply & reply) { reply.id = QueryID(reply.id.getNum() + 1); }));
	for(const int32_t option : {-1, 99, 100000, std::numeric_limits<int32_t>::max(), std::numeric_limits<int32_t>::min()})
		EXPECT_TRUE(refused([option](HeroChoiceReply & reply) { reply.option = option; })) << option;
	EXPECT_TRUE(refused([](HeroChoiceReply & reply) { reply.option = newHorizonsLevelUp::rerollReply(0); }))
		<< "only Connoisseur offers another card";
	ASSERT_TRUE(answerOrdinaryLevelUp(*gameHandler, OWNER));
	EXPECT_FALSE(answerChoice(*gameHandler, choice, 0)) << "an answered choice is gone";
}

TEST_F(PendingHeroChoiceTest, ABattleThatOpensWhileAChoiceWaitsRefusesNothing)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 1);
	gainLevels(*gameHandler, defenderSideHero, 2);
	const auto mine = openChoice(hero);
	const auto theirs = openChoice(defenderSideHero);
	ASSERT_TRUE(mine && theirs);
	const auto option = ordinaryLevelUpReply(*theirs, *gameState());
	const int ranks = skillRanks(*defenderSideHero);
	ASSERT_TRUE(option);
	ASSERT_NO_FATAL_FAILURE(openBattle());

	// This is the refused request of the two earlier defects: the answer was already on its way.
	EXPECT_TRUE(send(*gameHandler, choiceReply(*theirs, *option)));
	EXPECT_TRUE(send(*gameHandler, choiceReply(*theirs, std::nullopt)));
	EXPECT_EQ(counting.refused, 0);
	EXPECT_EQ(skillRanks(*defenderSideHero), ranks) << "a fighting hero does not change";
	ASSERT_TRUE(defenderSideHero->getChoices().current->answer);
	EXPECT_EQ(defenderSideHero->getChoices().count(), 1u) << "the answered choice is no longer asked";

	gameHandler->battles->cheatBattleVictory(OTHER);
	ASSERT_NO_FATAL_FAILURE(leaveResults(0));
	EXPECT_EQ(gameState()->getBattle(OTHER), nullptr);
	EXPECT_EQ(skillRanks(*defenderSideHero), ranks + 1);
	ASSERT_TRUE(defenderSideHero->getChoices().current);
	EXPECT_FALSE(defenderSideHero->getChoices().current->answer);
	EXPECT_NE(defenderSideHero->getChoices().current->id, theirs->queryID) << "the second level's choice follows";
	EXPECT_EQ(counting.refused, 0);
}

TEST_F(PendingHeroChoiceTest, AnAnswerHeldInABattleSurvivesTheReplayAndCountsOnce)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gameState()->getPlayerState(OTHER)->human = false; // Only a fight with a computer player can be replayed.
	gainLevels(*gameHandler, hero, 1);
	const auto choice = openChoice(hero);
	ASSERT_TRUE(choice);
	const int ranks = skillRanks(*hero);
	ASSERT_NO_FATAL_FAILURE(openBattle());
	ASSERT_TRUE(send(*gameHandler, choiceReply(*choice, *ordinaryLevelUpReply(*choice, *gameState()))));
	const auto held = hero->getChoices();
	ASSERT_TRUE(held.current->answer);

	gameHandler->battles->cheatBattleVictory(OWNER);
	const auto results = gameHandler->queries->topQuery(OWNER);
	ASSERT_TRUE(results);
	ASSERT_EQ(results->getType(), QueryType::BattleDialog);
	ASSERT_NO_FATAL_FAILURE(leaveResults(1));
	ASSERT_NE(gameState()->getBattle(OWNER), nullptr) << "the battle is fought again";
	EXPECT_EQ(hero->getChoices(), held);
	EXPECT_EQ(skillRanks(*hero), ranks);

	gameHandler->battles->cheatBattleVictory(OWNER);
	ASSERT_NO_FATAL_FAILURE(leaveResults(0));
	ASSERT_EQ(gameState()->getBattle(OWNER), nullptr);
	EXPECT_EQ(skillRanks(*hero), ranks + 1);
	EXPECT_FALSE(hero->getChoices().isCurrent(choice->queryID));
	EXPECT_EQ(counting.refused, 0);
}

TEST_F(PendingHeroChoiceTest, AnAnswerHeldInABattleIsPartOfTheSave)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 2);
	const auto choice = openChoice(hero);
	ASSERT_TRUE(choice);
	const auto option = ordinaryLevelUpReply(*choice, *gameState());
	const int ranks = skillRanks(*hero);
	ASSERT_NO_FATAL_FAILURE(openBattle());
	ASSERT_TRUE(send(*gameHandler, choiceReply(*choice, *option)));
	const auto held = hero->getChoices();
	const auto loaded = reload(*gameHandler);
	ASSERT_TRUE(loaded.hero);
	EXPECT_EQ(loaded.hero->getChoices(), held);
	// A loaded game goes on before the battle, so the answer is applied at the first quiet moment.
	ASSERT_EQ(loaded.world->getBattle(OWNER), nullptr);
	loaded.handler->onAdvInterfaceReady(OWNER);
	EXPECT_EQ(skillRanks(*loaded.hero), ranks + 1);
	ASSERT_TRUE(loaded.hero->getChoices().current);
	EXPECT_EQ(loaded.hero->getChoices().current->gained.level, 3);
	EXPECT_FALSE(loaded.hero->getChoices().current->answer);
	EXPECT_EQ(skillRanks(*hero), ranks) << "the running battle is untouched";
}

TEST_F(PendingHeroChoiceTest, TheConnoisseurRerollIsNeitherUndoneNorRepeated)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const SecondarySkill learning(SecondarySkill::decode(LEARNING_ID));
	const auto take = [&](const char * wanted, int rank)
	{
		for(const auto & candidate : PerkSelectionOperation(hero->getPerkState()).eligibleCandidates(LEARNING_ID, rank))
			if(candidate.requiredRank == rank && (!wanted || candidate.selection.perkId == wanted))
			{
				hero->applyPerkSelection(candidate.selection);
				return true;
			}
		return false;
	};
	gameHandler->changeSecSkill(hero, learning, 1, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(take(nullptr, 1));
	gameHandler->changeSecSkill(hero, learning, 2, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(take("new-horizons:learning.connoisseur", 2));
	gainLevels(*gameHandler, hero, 1);
	const auto choice = openChoice(hero);
	ASSERT_TRUE(choice);
	ASSERT_TRUE(choice->hlu.optionalRerollAvailable);
	const size_t card = choice->hlu.fourOffers.skills[1] != SecondarySkill::NONE ? 1 : 0;

	// The same request from the same save gives the same card.
	const auto twin = reload(*gameHandler);
	twin.handler->onAdvInterfaceReady(OWNER);
	twin.handler->randomizer->getDefault().nextInt();
	ASSERT_TRUE(answerChoice(*gameHandler, choice, newHorizonsLevelUp::rerollReply(card)));
	ASSERT_TRUE(answerChoice(*twin.handler, openChoice(twin.hero), newHorizonsLevelUp::rerollReply(card)));
	const auto rerolled = openChoice(hero);
	EXPECT_NE(rerolled->hlu.fourOffers.skills[card], choice->hlu.fourOffers.skills[card]);
	EXPECT_EQ(openChoice(twin.hero)->hlu.fourOffers, rerolled->hlu.fourOffers);

	ASSERT_TRUE(gameHandler->heroChoiceReply(choiceReply(*rerolled, std::nullopt)));
	const auto loaded = reload(*gameHandler);
	loaded.handler->onAdvInterfaceReady(OWNER);
	const auto reopened = openChoice(loaded.hero);
	ASSERT_TRUE(reopened);
	EXPECT_EQ(reopened->hlu.fourOffers, rerolled->hlu.fourOffers);
	EXPECT_FALSE(reopened->hlu.optionalRerollAvailable);
	EXPECT_FALSE(answerChoice(*loaded.handler, reopened, newHorizonsLevelUp::rerollReply(0)));
	EXPECT_FALSE(answerChoice(*loaded.handler, reopened, newHorizonsLevelUp::rerollReply(1)));
	EXPECT_EQ(openChoice(loaded.hero)->hlu.fourOffers, rerolled->hlu.fourOffers);
}

TEST_F(PendingHeroChoiceTest, ADefeatedHeroTakesItsChoicesToTheTavernAndItsNextOwner)
{
	ASSERT_NO_FATAL_FAILURE(prepare([](TinyH3M::TinyH3MBuilder & map) { map.town({20, 20, 0}, FactionID::CASTLE, OWNER); }));
	gainLevels(*gameHandler, defenderSideHero, 2);
	const auto pending = defenderSideHero->getChoices();
	const auto type = defenderSideHero->getHeroTypeID();
	const auto late = choiceReply(*openChoice(defenderSideHero), 0);
	ASSERT_NO_FATAL_FAILURE(openBattle());
	gameHandler->battles->cheatBattleVictory(OWNER);
	ASSERT_NO_FATAL_FAILURE(leaveResults(0));
	ASSERT_EQ(gameState()->getHero(late.hero), nullptr);
	EXPECT_FALSE(gameHandler->heroChoiceReply(late)) << "nobody answers for a hero that is gone";

	SetAvailableHero offer;
	offer.player = OWNER;
	offer.slotID = TavernHeroSlot::NATIVE;
	offer.roleID = TavernSlotRole::SINGLE_UNIT;
	offer.hid = type;
	offer.replenishPoints = false;
	offer.army.setCreature(SlotID(0), CreatureID(0), 1);
	gameHandler->sendAndApply(offer);
	gameHandler->giveResource(OWNER, EGameResID::GOLD, 100000);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_TRUE(town);
	ASSERT_TRUE(gameHandler->heroPool->hireHero(town->id, type, OWNER, HeroTypeID::NONE));
	const auto * hired = town->getVisitingHero();
	ASSERT_TRUE(hired);
	ASSERT_EQ(hired->getHeroTypeID(), type);
	ASSERT_EQ(hired->getChoices().count(), pending.count());
	EXPECT_NE(hired->getChoices().current->id, pending.current->id) << "the new owner is asked anew";
	EXPECT_EQ(hired->getChoices().current->fourOffers, pending.current->fourOffers);
	EXPECT_EQ(hired->getChoices().levels, pending.levels);
	const auto choice = openChoice(hired);
	EXPECT_TRUE(answerChoice(*gameHandler, choice, *ordinaryLevelUpReply(*choice, *gameState())));
}

TEST_F(PendingHeroChoiceTest, TheNextScenarioKeepsTheChoicesUnderNewNumbers)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 3);
	CampaignState campaign;
	const auto node = campaign.crossoverSerialize(hero);
	const auto transferred = campaign.crossoverDeserialize(node, &gameState()->getMap());
	ASSERT_TRUE(transferred);
	const auto & choices = transferred->getChoices();
	ASSERT_TRUE(choices.current);
	EXPECT_FALSE(choices.current->id.hasValue()) << "query numbers belong to one game";
	EXPECT_EQ(choices.current->fourOffers, hero->getChoices().current->fourOffers);
	EXPECT_EQ(choices.current->gained, hero->getChoices().current->gained);
	EXPECT_EQ(choices.levels, hero->getChoices().levels);

	hero->accessChoices() = choices;
	gameHandler->resumeHeroProgression(OWNER);
	const auto choice = openChoice(hero);
	ASSERT_TRUE(choice);
	EXPECT_TRUE(choice->queryID.hasValue());
	EXPECT_TRUE(answerChoice(*gameHandler, choice, *ordinaryLevelUpReply(*choice, *gameState())));
}

TEST_F(PendingHeroChoiceTest, AnOfferOfAnEarlierFormatBecomesTheHerosChoice)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 1);
	const auto stored = newHorizonsLevelUp::currentOffer(*hero);
	std::map<ObjectInstanceID, HeroLevelUp> saved{{hero->id, stored}};
	saved.begin()->second.restoredOffer = true;
	CMemorySerializer memory;
	memory.oser.version = memory.iser.version = ESerializationVersion::NEW_HORIZONS_INSPECTED_NEUTRAL_ARMIES;
	memory.oser & saved;
	std::map<ObjectInstanceID, HeroLevelUp> read;
	memory.iser & read;
	hero->accessChoices() = {};
	const auto level = hero->level;
	gameHandler->adoptSavedHeroProgression(read);
	const auto choice = openChoice(hero);
	ASSERT_TRUE(choice);
	EXPECT_EQ(hero->level, level) << "the level was applied before the save";
	EXPECT_EQ(choice->hlu.fourOffers, stored.fourOffers);
	EXPECT_EQ(choice->hlu.primaryGains, stored.primaryGains);
	EXPECT_EQ(hero->getChoices().count(), 1u);
	EXPECT_TRUE(answerChoice(*gameHandler, choice, *ordinaryLevelUpReply(*choice, *gameState())));
	EXPECT_TRUE(hero->getChoices().empty());
}

namespace
{
constexpr auto MARSHAL = "new-horizons:marshal";
constexpr auto PALADIN = "new-horizons:paladin";

class ChampionClassChoiceTest : public PendingHeroChoiceTest
{
protected:
	/// Answers every other choice, and returns the champion class choice once it is open.
	std::shared_ptr<OpenHeroChoice> nextChampionChoice(CGameHandler & handler, const CGHeroInstance * who)
	{
		for(auto choice = openChoice(who); choice; choice = openChoice(who))
		{
			if(choice->kind == HeroChoiceKind::CHAMPION_CLASS)
				return choice;
			const auto reply = ordinaryLevelUpReply(*choice, handler.gameState());
			if(!reply || !answerChoice(handler, choice, *reply))
			{
				ADD_FAILURE() << "a choice of level " << who->level << " takes no answer";
				return nullptr;
			}
		}
		return nullptr;
	}
	/// The first player hires a hero that lies in the pool, in its only town.
	const CGHeroInstance * hire(HeroTypeID type)
	{
		SetAvailableHero offer;
		offer.player = OWNER;
		offer.slotID = TavernHeroSlot::NATIVE;
		offer.roleID = TavernSlotRole::SINGLE_UNIT;
		offer.hid = type;
		offer.replenishPoints = false;
		offer.army.setCreature(SlotID(0), CreatureID(0), 1);
		gameHandler->sendAndApply(offer);
		gameHandler->giveResource(OWNER, EGameResID::GOLD, 100000);
		const auto * town = gameState()->getPlayerState(OWNER)->getTowns().front();
		EXPECT_TRUE(gameHandler->heroPool->hireHero(town->id, type, OWNER, HeroTypeID::NONE));
		return town->getVisitingHero();
	}
	void askedByTheNextOwner(bool dismissed)
	{
		ASSERT_NO_FATAL_FAILURE(prepare([](TinyH3M::TinyH3MBuilder & map)
		{
			map.town({20, 20, 0}, FactionID::CASTLE, OWNER).town({25, 25, 0}, FactionID::TOWER, OTHER);
		}));
		gainLevels(*gameHandler, defenderSideHero, 14);
		const auto choice = nextChampionChoice(*gameHandler, defenderSideHero);
		ASSERT_TRUE(choice);
		const auto type = defenderSideHero->getHeroTypeID();
		const auto late = choiceReply(*choice, 0);
		if(dismissed)
		{
			ASSERT_TRUE(gameHandler->removeObject(defenderSideHero, OTHER));
		}
		else
		{
			ASSERT_NO_FATAL_FAILURE(openBattle());
			gameHandler->battles->cheatBattleVictory(OWNER);
			ASSERT_NO_FATAL_FAILURE(leaveResults(0));
		}
		ASSERT_EQ(gameState()->getHero(late.hero), nullptr);
		EXPECT_FALSE(gameHandler->heroChoiceReply(late)) << "nobody answers for a hero that is gone";

		const auto * hired = hire(type);
		ASSERT_TRUE(hired);
		EXPECT_FALSE(hired->getChampionClass());
		const auto again = nextChampionChoice(*gameHandler, hired);
		ASSERT_TRUE(again);
		EXPECT_NE(again->queryID, choice->queryID);
		ASSERT_TRUE(answerChoice(*gameHandler, again, 1));
		EXPECT_TRUE(hired->getChampionClass());
	}

	void askedWhenAHeroOfHighLevelJoins(bool prison)
	{
		ASSERT_NO_FATAL_FAILURE(prepare([](TinyH3M::TinyH3MBuilder & map)
		{
			map.town({20, 20, 0}, FactionID::CASTLE, OWNER).hero({11, 5, 0}, HeroTypeID(HeroTypeID::decode("core:valeska")), OWNER)
				.heroExperience(static_cast<uint32_t>(LIBRARY->heroh->reqExp(20))).heroGarrison({{CreatureID(0), 5}});
		}));
		auto * high = findHeroAt({11, 5, 0});
		ASSERT_TRUE(high);
		ASSERT_EQ(high->level, 20);
		const CGHeroInstance * joined = high;
		if(prison)
		{
			gameHandler->setOwner(high, PlayerColor::NEUTRAL);
			high->ID = Obj::PRISON;
			high->onHeroVisit(*gameHandler, hero);
			EXPECT_EQ(high->ID, Obj::HERO);
			EXPECT_EQ(high->getOwner(), OWNER);
		}
		else
		{
			const auto type = high->getHeroTypeID();
			ASSERT_TRUE(gameHandler->removeObject(high, OWNER));
			joined = hire(type);
			ASSERT_TRUE(joined);
		}
		EXPECT_EQ(joined->level, 20);
		const auto choice = nextChampionChoice(*gameHandler, joined);
		ASSERT_TRUE(choice);
		ASSERT_TRUE(answerChoice(*gameHandler, choice, 1));
		EXPECT_EQ(joined->getChampionClass()->id, PALADIN);
	}

	static std::string shown(const CGHeroInstance * who) { return LIBRARY->generaltexth->translate(who->getClassNameTextID()); }
};
}

TEST_F(ChampionClassChoiceTest, IsOfferedOnceAtLevelFifteenAndCannotBePutOff)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto heroClass = hero->getHeroClassID();
	const auto baseName = hero->getClassNameTextID();
	gainLevels(*gameHandler, hero, 13);
	ASSERT_EQ(hero->level, 14);
	EXPECT_FALSE(nextChampionChoice(*gameHandler, hero));
	gainLevels(*gameHandler, hero, 1);
	const auto choice = nextChampionChoice(*gameHandler, hero);
	ASSERT_TRUE(choice);
	EXPECT_EQ(hero->getClassNameTextID(), baseName);

	EXPECT_FALSE(send(*gameHandler, choiceReply(*choice, std::nullopt))) << "it cannot be put off";
	for(const int unoffered : {-1, 2})
		EXPECT_FALSE(send(*gameHandler, choiceReply(*choice, unoffered)));
	ASSERT_TRUE(openChoice(hero));
	EXPECT_EQ(openChoice(hero)->queryID, choice->queryID);
	EXPECT_FALSE(hero->getChampionClass());

	const auto odds = hero->getHeroClass()->primarySkillLowLevel;
	ASSERT_TRUE(send(*gameHandler, choiceReply(*choice, 0)));
	ASSERT_TRUE(hero->getChampionClass());
	EXPECT_EQ(hero->getChampionClass()->id, MARSHAL);
	EXPECT_EQ(shown(hero), "Marshal");
	EXPECT_EQ(hero->getBaseClassNameTextID(), baseName);
	EXPECT_EQ(hero->getHeroClassID(), heroClass);
	EXPECT_EQ(hero->getHeroClass()->primarySkillLowLevel, odds);
	EXPECT_FALSE(send(*gameHandler, choiceReply(*choice, 1))) << "the choice is final";
	gainLevels(*gameHandler, hero, 5);
	EXPECT_FALSE(nextChampionChoice(*gameHandler, hero));
	EXPECT_EQ(hero->getChampionClass()->id, MARSHAL);
}

TEST_F(ChampionClassChoiceTest, SurvivesASaveBeforeAndAfterTheAnswer)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 14);
	const auto choice = nextChampionChoice(*gameHandler, hero);
	ASSERT_TRUE(choice);
	auto waiting = reload(*gameHandler);
	const auto restored = openChoice(waiting.hero);
	ASSERT_TRUE(restored);
	EXPECT_EQ(restored->kind, HeroChoiceKind::CHAMPION_CLASS);
	EXPECT_EQ(restored->queryID, choice->queryID);
	ASSERT_TRUE(answerChoice(*waiting.handler, restored, 1));
	EXPECT_EQ(waiting.hero->getChampionClass()->id, PALADIN);

	const auto rows = Selector::sourceTypeSel(BonusSource::CHAMPION_CLASS);
	ASSERT_TRUE(answerChoice(*gameHandler, choice, 1));
	EXPECT_EQ(hero->getBonuses(rows)->size(), 1u);
	const auto chosen = reload(*gameHandler);
	ASSERT_TRUE(chosen.hero->getChampionClass());
	EXPECT_EQ(chosen.hero->getChampionClass()->id, PALADIN);
	EXPECT_EQ(chosen.hero->getBonuses(rows)->size(), 1u) << "loading adds no second copy";
	EXPECT_FALSE(nextChampionChoice(*chosen.handler, chosen.hero));
}

TEST_F(ChampionClassChoiceTest, IsCarriedToTheNextScenarioWithItsPassive)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 14);
	ASSERT_TRUE(answerChoice(*gameHandler, nextChampionChoice(*gameHandler, hero), 1));
	CampaignState campaign;
	const auto transferred = campaign.crossoverDeserialize(campaign.crossoverSerialize(hero), &gameState()->getMap());
	ASSERT_TRUE(transferred);
	ASSERT_TRUE(transferred->getChampionClass());
	EXPECT_EQ(transferred->getChampionClass()->id, PALADIN);
	EXPECT_EQ(transferred->getBonuses(Selector::sourceTypeSel(BonusSource::CHAMPION_CLASS))->size(), 1u);
}

TEST_F(ChampionClassChoiceTest, IsAskedAgainWhenTheNextScenarioSetsTheLevelBack)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto rows = Selector::sourceTypeSel(BonusSource::CHAMPION_CLASS);
	const auto freshCommand = CampaignState().crossoverSerialize(hero)["commandProgression"];
	gainLevels(*gameHandler, hero, 14);
	ASSERT_TRUE(answerChoice(*gameHandler, nextChampionChoice(*gameHandler, hero), 1));
	while(const auto choice = openChoice(hero))
		ASSERT_TRUE(answerChoice(*gameHandler, choice, *ordinaryLevelUpReply(*choice, *gameState())));
	hero->dropChampionClassBelowItsLevel();
	ASSERT_TRUE(hero->getChampionClass()) << "a hero who keeps the level keeps the class";

	// A scenario that takes the experience away: the next one derives the level from what is left.
	CampaignState campaign;
	auto record = campaign.crossoverSerialize(hero);
	record["experience"].Integer() = 50;
	record["commandProgression"] = freshCommand;
	const auto transferred = campaign.crossoverDeserialize(record, &gameState()->getMap());
	ASSERT_TRUE(transferred);
	ASSERT_LT(transferred->level, 15);
	EXPECT_FALSE(transferred->getChampionClass());
	EXPECT_TRUE(transferred->getBonuses(rows)->empty());
	EXPECT_FALSE(transferred->canChooseChampionClass());
	transferred->exp = LIBRARY->heroh->reqExp(15);
	EXPECT_TRUE(transferred->canChooseChampionClass()) << "asked again at the champion level";
}

TEST_F(ChampionClassChoiceTest, OnlyABattleShowsAnotherHerosLevelClassAndPassive)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto baseName = hero->getClassNameTextID();
	EXPECT_TRUE(InfoAboutHero(hero, InfoAboutHero::INBATTLE).details->championPassive.empty());
	gainLevels(*gameHandler, hero, 14);
	ASSERT_TRUE(answerChoice(*gameHandler, nextChampionChoice(*gameHandler, hero), 1));
	const InfoAboutHero inBattle(hero, InfoAboutHero::INBATTLE);
	EXPECT_EQ(inBattle.details->level, 15);
	EXPECT_EQ(inBattle.details->classNameTextID, hero->getChampionClass()->nameTextID);
	EXPECT_NE(inBattle.details->classNameTextID, baseName);
	EXPECT_EQ(inBattle.details->championPassive, hero->getChampionClass()->description());
	const InfoAboutHero onTheMap(hero, InfoAboutHero::DETAILED);
	EXPECT_EQ(onTheMap.details->level, 0);
	EXPECT_TRUE(onTheMap.details->classNameTextID.empty());
	EXPECT_TRUE(onTheMap.details->championPassive.empty());
}

TEST_F(ChampionClassChoiceTest, AHeroPlacedAboveTheLevelChoosesOnTheFirstTurn)
{
	ASSERT_NO_FATAL_FAILURE(prepare([](TinyH3M::TinyH3MBuilder & map)
	{
		map.hero({11, 5, 0}, HeroTypeID(HeroTypeID::decode("core:valeska")), OWNER)
			.heroExperience(static_cast<uint32_t>(LIBRARY->heroh->reqExp(20))).heroGarrison({{CreatureID(0), 5}});
	}));
	auto * placed = findHeroAt({11, 5, 0});
	ASSERT_TRUE(placed);
	ASSERT_EQ(placed->level, 20);
	EXPECT_FALSE(placed->getChampionClass());
	gameHandler->onPlayerTurnStarted(OWNER);
	const auto choice = openChoice(placed);
	ASSERT_TRUE(choice);
	EXPECT_EQ(choice->kind, HeroChoiceKind::CHAMPION_CLASS) << "it comes before the Skills of the earlier levels";
	ASSERT_TRUE(answerChoice(*gameHandler, choice, 0));
	EXPECT_EQ(shown(placed), "Marshal");
}

TEST_F(ChampionClassChoiceTest, NobodyElseAnswersForTheHero)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 14);
	const auto choice = nextChampionChoice(*gameHandler, hero);
	ASSERT_TRUE(choice);
	auto reply = choiceReply(*choice, 1);
	reply.player = OTHER;
	EXPECT_FALSE(gameHandler->heroChoiceReply(reply));
	EXPECT_FALSE(hero->getChampionClass());
	ASSERT_TRUE(openChoice(hero));
	EXPECT_EQ(openChoice(hero)->queryID, choice->queryID);
	EXPECT_TRUE(answerChoice(*gameHandler, choice, 1));
}

TEST_F(ChampionClassChoiceTest, AnAnswerDuringABattleCountsWhenTheBattleEnds)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 14);
	const auto choice = nextChampionChoice(*gameHandler, hero);
	ASSERT_TRUE(choice);
	ASSERT_NO_FATAL_FAILURE(openBattle());
	EXPECT_TRUE(send(*gameHandler, choiceReply(*choice, 1)));
	EXPECT_FALSE(hero->getChampionClass()) << "a fighting hero does not change";
	ASSERT_TRUE(hero->getChoices().current->answer);
	const auto rows = Selector::sourceTypeSel(BonusSource::CHAMPION_CLASS);
	EXPECT_TRUE(hero->getBonuses(rows)->empty());

	gameHandler->battles->cheatBattleVictory(OWNER);
	ASSERT_NO_FATAL_FAILURE(leaveResults(0));
	ASSERT_EQ(gameState()->getBattle(OWNER), nullptr);
	ASSERT_TRUE(hero->getChampionClass());
	EXPECT_EQ(hero->getChampionClass()->id, PALADIN);
	EXPECT_EQ(hero->getBonuses(rows)->size(), 1u);
	EXPECT_EQ(counting.refused, 0);
}

TEST_F(ChampionClassChoiceTest, IsAskedOnceWhenOneGainPassesTheLevel)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	gainLevels(*gameHandler, hero, 13);
	ASSERT_FALSE(nextChampionChoice(*gameHandler, hero));
	ASSERT_EQ(hero->level, 14);
	gainLevels(*gameHandler, hero, 2);
	ASSERT_EQ(hero->level, 16);
	const int ranks = skillRanks(*hero);
	const auto choice = nextChampionChoice(*gameHandler, hero);
	ASSERT_TRUE(choice);
	ASSERT_TRUE(answerChoice(*gameHandler, choice, 0));
	EXPECT_EQ(hero->getChampionClass()->id, MARSHAL);
	EXPECT_FALSE(nextChampionChoice(*gameHandler, hero)) << "once, not for each level";
	EXPECT_TRUE(hero->getChoices().empty());
	EXPECT_GE(skillRanks(*hero), ranks + 2) << "both levels gave their Skill or perk";
}

TEST_F(ChampionClassChoiceTest, ALostHeroIsAskedByTheNextOwner)
{
	askedByTheNextOwner(false);
}

TEST_F(ChampionClassChoiceTest, ADismissedHeroIsAskedByTheNextOwner)
{
	askedByTheNextOwner(true);
}

TEST_F(ChampionClassChoiceTest, AHeroOfHighLevelFromATavernIsAsked)
{
	askedWhenAHeroOfHighLevelJoins(false);
}

TEST_F(ChampionClassChoiceTest, AHeroOfHighLevelFromAPrisonIsAsked)
{
	askedWhenAHeroOfHighLevelJoins(true);
}

TEST_F(ChampionClassChoiceTest, TheComputerNeverTakesAClassWithoutItsPassiveWhileTheOtherHasOne)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
	for(const auto & heroClass : LIBRARY->heroclassesh->objects)
	{
		hero->replaceCapturedPrimaryGrowthRules(resolveHeroRules(rules, heroClass->getId()));
		const auto * pair = hero->getChampionClassRules();
		if(!pair)
			continue;
		for(const int built : {0, 1})
		{
			auto changed = *pair;
			changed.classes[built].implemented = true;
			changed.classes[1 - built].implemented = false;
			EXPECT_EQ(championClassAI::choose(changed, *hero), built) << changed.classes[built].id;
		}
		const auto & classes = pair->classes;
		if(classes[0].implemented != classes[1].implemented)
		{
			EXPECT_TRUE(classes[championClassAI::choose(*hero)].implemented) << heroClass->getJsonKey();
		}
	}
}

TEST_F(ChampionClassChoiceTest, TheComputerBreaksATieByTheIdentifierInWhateverOrderTheRulesNameTheClasses)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ChampionClassRules pair;
	pair.classes[0].id = "new-horizons:bbb";
	pair.classes[1].id = "new-horizons:aaa";
	ASSERT_EQ(championClassAI::score(pair.classes[0], *hero), championClassAI::score(pair.classes[1], *hero));
	EXPECT_EQ(championClassAI::choose(pair, *hero), 1);
	std::swap(pair.classes[0], pair.classes[1]);
	EXPECT_EQ(championClassAI::choose(pair, *hero), 0);
	for(auto & entry : pair.classes)
		entry.implemented = false;
	EXPECT_EQ(championClassAI::choose(pair, *hero), 0) << "two classes without a passive";
}

TEST_F(ChampionClassChoiceTest, TheComputerCountsAnOutfitThatTheHeroWillWear)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	hero->replaceCapturedPrimaryGrowthRules(resolveHeroRules(JsonNode(JsonPath::builtin("config/newHorizonsHeroes")),
		HeroClassID(HeroClassID::decode("core:alchemist"))));
	const auto * artificer = hero->getChampionClassRules()->find("new-horizons:artificer");
	ASSERT_TRUE(artificer);
	ASSERT_EQ(hero->wornItemCount(), 0);
	// 1% damage and 1% Health for each of the six items that a hero wears in the middle of a game.
	EXPECT_NEAR(championClassAI::score(*artificer, *hero), 12, 0.001);
}

TEST_F(ChampionClassChoiceTest, TheComputerGivesEveryBuiltPassiveAWorthForAHeroWhoCanUseIt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	hero->clearSlots();
	int slot = 0;
	for(const char * creature : {"core:swordsman", "core:archer", "core:skeleton", "core:mightyGorgon", "core:mage", "core:airElemental"})
		hero->addToSlot(SlotID(slot++), CreatureID(CreatureID::decode(creature)), 10);
	if(!hero->hasSpellbook())
		giveArtifact(hero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
	for(const auto & spell : LIBRARY->spellh->objects)
		if(spell && spell->isCombat() && !spell->isSpecial() && !spell->isCreatureAbility())
			hero->addSpellToSpellbook(spell->getId());
	const JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
	for(const auto & heroClass : LIBRARY->heroclassesh->objects)
	{
		hero->replaceCapturedPrimaryGrowthRules(resolveHeroRules(rules, heroClass->getId()));
		if(const auto * pair = hero->getChampionClassRules())
			for(const auto & entry : pair->classes)
				if(entry.implemented)
				{
					const double worth = championClassAI::score(entry, *hero);
					EXPECT_GT(worth, 0) << entry.id;
					EXPECT_LT(worth, 60) << entry.id;
				}
	}
}
