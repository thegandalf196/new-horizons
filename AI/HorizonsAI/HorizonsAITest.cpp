/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "AdventurePlanner.h"
#include "../ChampionClassChoice.h"
#include "../../test/mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/CGlobalAI.h"
#include "../../lib/callback/IClient.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/entities/hero/NewHorizonsMasteryRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/Component.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace
{
const PlayerColor aiPlayer(0), aiOpponent(1);

// Stands in for the client and the server. It records every request of the real
// controller and lets the test decide whether the server accepts it. Nothing is
// applied to the game state, so a turn must end by the controller's own bounds.
class ScriptedAuthority final : public IClient
{
public:
	struct Request
	{
		int id;
		std::unique_ptr<CPackForServer> pack;
		bool realized = false;
	};
	std::shared_ptr<CGlobalAI> controller;
	std::vector<Request> requests;
	std::function<bool(const CPackForServer &)> accepts = [](const CPackForServer &) { return true; };

	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &, const BattleStateInfoForRetreat &) override { return {}; }
	int sendRequest(const CPackForServer & request, PlayerColor player, bool) override
	{
		const int id = static_cast<int>(requests.size()) + 1;
		auto copy = CMemorySerializer::deepCopy(request);
		copy->player = player;
		copy->requestID = id;
		requests.push_back({id, std::move(copy)});
		controller->requestSent(&request, id);
		return id;
	}

	void realize(Request & request, bool result)
	{
		request.realized = true;
		PackageApplied receipt(aiPlayer, static_cast<uint32_t>(request.id), 0, result);
		controller->requestRealized(&receipt);
	}

	/// Answers requests in sending order until none waits. False when the controller never settles.
	bool settle(size_t limit = 2000)
	{
		for(size_t next = 0; next < requests.size(); ++next)
		{
			if(next >= limit)
				return false;
			if(!requests[next].realized)
				realize(requests[next], accepts(*requests[next].pack));
		}
		return true;
	}

	template<typename Pack> std::vector<const Pack *> sent() const
	{
		std::vector<const Pack *> result;
		for(const auto & request : requests)
			if(const auto * pack = dynamic_cast<const Pack *>(request.pack.get()))
				result.push_back(pack);
		return result;
	}
};

template<typename Pack> bool is(const CPackForServer & pack)
{
	return dynamic_cast<const Pack *>(&pack) != nullptr;
}

class HorizonsAIController : public TinyMapGameTest
{
protected:
	ScriptedAuthority authority;
	std::shared_ptr<CCallback> callback;

	Services * gameServices() override { return LIBRARY; }

	void start(TinyH3M::TinyH3MBuilder map)
	{
		startWithMap(std::move(map));
		revealMap(aiPlayer);
		callback = makeCallback(aiPlayer, &authority);
		authority.controller = AIFactory::createAdventureAI("HorizonsAI");
		ASSERT_TRUE(authority.controller);
		authority.controller->initGameInterface(nullptr, callback);
	}

	void startField()
	{
		TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
		map.size(36).playerActive(aiPlayer).playerActive(aiOpponent)
			.hero({10,10,0}, HeroTypeID(0), aiPlayer).heroGarrison({{CreatureID::ARCHER, 20}})
			.resource({14,10,0}, GameResID::GOLD, 10)
			.resource({10,14,0}, GameResID::WOOD, 10)
			.hero({30,30,0}, HeroTypeID(1), aiOpponent).heroGarrison({{CreatureID::ARCHER, 20}});
		start(std::move(map));
	}

	/// What the server stores on a hero when it opens a choice.
	static void openChoice(CGHeroInstance & hero, QueryID id, HeroChoiceKind kind)
	{
		HeroChoice choice;
		choice.id = id;
		choice.kind = kind;
		choice.gained.level = static_cast<int32_t>(hero.level);
		hero.accessChoices().current = std::move(choice);
	}

	std::vector<int> answersTo(QueryID query) const
	{
		std::vector<int> result;
		for(const auto * reply : authority.sent<HeroChoiceReply>())
			if(reply->id == query)
				result.push_back(reply->option.value_or(-99));
		for(const auto * reply : authority.sent<QueryReply>())
			if(reply->qid == query)
				result.push_back(reply->reply.value_or(-99));
		return result;
	}
};

TEST_F(HorizonsAIController, rejectedReplyIsAnsweredAgainWithTheSafeAnswer)
{
	startField();
	const QueryID query(7);
	authority.controller->showBlockingDialog("", {Component(ComponentType::RESOURCE, GameResID(GameResID::GOLD), 500)},
		query, 0, true, false, false);
	ASSERT_EQ(answersTo(query), std::vector<int>({1}));
	authority.realize(authority.requests.back(), false);
	ASSERT_EQ(answersTo(query), std::vector<int>({1, 0}));
	authority.realize(authority.requests.back(), true);
	EXPECT_EQ(authority.requests.size(), 2u);
}

TEST_F(HorizonsAIController, anAnswerRefusedBecauseABattleBeganIsGivenAgainAfterIt)
{
	startField();
	const QueryID covered(7);
	authority.controller->showBlockingDialog("", {Component(ComponentType::RESOURCE, GameResID(GameResID::GOLD), 500)},
		covered, 0, true, false, false);
	authority.controller->playerBlocked(PlayerBlocked::UPCOMING_BATTLE, true);
	authority.realize(authority.requests.back(), false);
	EXPECT_EQ(answersTo(covered), std::vector<int>({1})) << "no answer can close it while the battle lasts";
	authority.controller->battleEnded();
	EXPECT_EQ(answersTo(covered), std::vector<int>({1, 1})) << "the choice itself was never wrong";
	authority.realize(authority.requests.back(), true);
	EXPECT_EQ(authority.requests.size(), 2u);
}

TEST_F(HorizonsAIController, aQueryThatRefusesEveryAnswerBoundsTheTurnAndAnAcceptedAnswerResumesIt)
{
	startField();
	const QueryID blocking(7);
	// The server keeps the query open: it refuses each answer and every later command.
	authority.accepts = [](const CPackForServer &) { return false; };
	authority.controller->showBlockingDialog("", {}, blocking, 0, false, true, false);
	ASSERT_TRUE(authority.settle());
	EXPECT_EQ(answersTo(blocking).size(), 3u);

	authority.controller->yourTurn(QueryID::NONE);
	ASSERT_TRUE(authority.settle()) << "the controller kept sending requests";
	EXPECT_EQ(authority.sent<EndTurn>().size(), 3u);
	// Three refused commands end the day's planning instead of trying every objective.
	EXPECT_LE(authority.sent<MoveHero>().size(), 3u);
	// Each refused EndTurn but the last answers the open query once more, with the safe answer.
	const auto answers = answersTo(blocking);
	EXPECT_GT(answers.size(), 3u);
	EXPECT_LE(answers.size(), 9u);
	EXPECT_TRUE(std::all_of(answers.begin() + 1, answers.end(), [](int answer) { return answer == 0; }));
	const auto quiet = authority.requests.size();
	ASSERT_TRUE(authority.settle());
	EXPECT_EQ(authority.requests.size(), quiet);

	// The server opens another query and accepts its answer: the turn can end now.
	authority.accepts = [](const CPackForServer &) { return true; };
	authority.controller->showBlockingDialog("", {}, QueryID(8), 0, false, true, false);
	ASSERT_TRUE(authority.settle());
	EXPECT_EQ(answersTo(QueryID(8)).size(), 1u);
	EXPECT_GT(authority.sent<EndTurn>().size(), 3u);
	EXPECT_TRUE(authority.requests.back().realized);
	EXPECT_TRUE(is<EndTurn>(*authority.requests.back().pack));
}

TEST_F(HorizonsAIController, rejectedEndTurnIsRetriedAndCappedAtThree)
{
	startField();
	int refusedEndTurns = 0;
	authority.accepts = [&](const CPackForServer & pack)
	{
		return !is<EndTurn>(pack) || ++refusedEndTurns > 1;
	};
	authority.controller->yourTurn(QueryID::NONE);
	ASSERT_TRUE(authority.settle());
	EXPECT_EQ(authority.sent<EndTurn>().size(), 2u);

	// A server that never accepts EndTurn gets three attempts a turn, not a busy loop.
	authority.requests.clear();
	authority.accepts = [](const CPackForServer & pack) { return !is<EndTurn>(pack); };
	authority.controller->yourTurn(QueryID::NONE);
	ASSERT_TRUE(authority.settle());
	EXPECT_EQ(authority.sent<EndTurn>().size(), 3u);
}

TEST_F(HorizonsAIController, rejectedFieldCommandIsNotRepeated)
{
	startField();
	authority.accepts = [](const CPackForServer & pack) { return !is<MoveHero>(pack); };
	authority.controller->yourTurn(QueryID::NONE);
	ASSERT_TRUE(authority.settle());
	const auto moves = authority.sent<MoveHero>();
	ASSERT_FALSE(moves.empty());
	std::set<std::vector<int3>> paths;
	for(const auto * move : moves)
		EXPECT_TRUE(paths.insert(move->path).second) << "a refused path was sent again";
	EXPECT_LE(moves.size(), 3u);
	EXPECT_EQ(authority.sent<EndTurn>().size(), 1u);
}

TEST_F(HorizonsAIController, emptyLevelUpOfferIsClosedWithZero)
{
	startField();
	auto * hero = findHeroByOwner(aiPlayer);
	ASSERT_TRUE(hero);
	std::vector<SecondarySkill> skills;
	authority.controller->heroGotLevel(hero, PrimarySkill::ATTACK, skills, {}, QueryID(9));
	EXPECT_EQ(answersTo(QueryID(9)), std::vector<int>({0}));
	authority.controller->heroGotLevel(nullptr, PrimarySkill::ATTACK, skills, {}, QueryID(10));
	EXPECT_EQ(answersTo(QueryID(10)), std::vector<int>({0}));
	authority.controller->heroGotFourOfferLevel(nullptr, PrimarySkill::ATTACK, {}, QueryID(11), false, QueryID::NONE, 2);
	EXPECT_EQ(answersTo(QueryID(11)), std::vector<int>({0}));
}

/// Both heroes lead Orcs; under Jabarkas they may not shoot.
TEST_F(HorizonsAIController, archeryIsLearnedForTroopsThatShoot)
{
	for(const auto * name : {"core:jabarkas", "core:gretchin"})
	{
		SCOPED_TRACE(name);
		authority.controller.reset();
		authority.requests.clear();
		TearDown();
		SetUp();
		TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
		map.size(36).playerActive(aiPlayer)
			.hero({10,10,0}, HeroTypeID(HeroTypeID::decode(name)), aiPlayer).heroGarrison({{CreatureID(88), 20}});
		start(std::move(map));
		std::vector<SecondarySkill> skills{SecondarySkill(SecondarySkill::decode("new-horizons:offense")),
			SecondarySkill(SecondarySkill::decode("new-horizons:archery"))};
		authority.controller->heroGotLevel(findHeroByOwner(aiPlayer), PrimarySkill::ATTACK, skills, {}, QueryID(9));
		EXPECT_EQ(answersTo(QueryID(9)), std::vector<int>({std::string(name) == "core:gretchin" ? 1 : 0}));
	}
}

TEST_F(HorizonsAIController, masteryOfferThatCannotBeScoredStillGetsALegalAnswer)
{
	startField();
	auto * hero = findHeroByOwner(aiPlayer);
	ASSERT_TRUE(hero);
	// Not a valid offer: the scorer throws. The dedicated reply must still close the query.
	newHorizonsHeroes::MasteryOffer offer;
	offer.hero = hero->id;
	offer.player = aiPlayer;
	offer.sequence = 4;
	openChoice(*hero, QueryID(12), HeroChoiceKind::MASTERY);
	authority.controller->heroGotMastery(offer, QueryID(12));
	const auto replies = authority.sent<HeroChoiceReply>();
	ASSERT_EQ(replies.size(), 1u);
	EXPECT_EQ(replies.front()->hero, hero->id);
	EXPECT_EQ(replies.front()->id, QueryID(12));
	EXPECT_EQ(replies.front()->option, 0);
	// A refused dedicated reply is repeated with the first choice, a bounded number of times.
	authority.accepts = [](const CPackForServer &) { return false; };
	ASSERT_TRUE(authority.settle());
	EXPECT_EQ(authority.sent<HeroChoiceReply>().size(), 3u);
}

TEST_F(HorizonsAIController, aHerosChoiceIsNeverAnsweredDuringABattle)
{
	startField();
	auto * hero = findHeroByOwner(aiPlayer);
	ASSERT_TRUE(hero);
	authority.controller->playerBlocked(PlayerBlocked::UPCOMING_BATTLE, true);
	openChoice(*hero, QueryID(13), HeroChoiceKind::ADVANCEMENT);
	authority.controller->heroChoicePending(hero);
	EXPECT_TRUE(authority.requests.empty()) << "the battle covers every other command of this player";
	authority.controller->battleEnded();
	EXPECT_EQ(answersTo(QueryID(13)), std::vector<int>({0}));
	authority.controller->heroChoicePending(hero);
	EXPECT_EQ(authority.requests.size(), 1u) << "one choice is answered once";
}

TEST_F(HorizonsAIController, aWaitingChoiceIsMadeBeforeTheTurnIsPlayed)
{
	startField();
	auto * hero = findHeroByOwner(aiPlayer);
	ASSERT_TRUE(hero);
	openChoice(*hero, QueryID(14), HeroChoiceKind::ADVANCEMENT);
	authority.controller->yourTurn(QueryID::NONE);
	ASSERT_FALSE(authority.requests.empty());
	const auto * first = dynamic_cast<const HeroChoiceReply *>(authority.requests.front().pack.get());
	ASSERT_TRUE(first);
	EXPECT_EQ(first->id, QueryID(14));
}

TEST_F(HorizonsAIController, theChampionClassIsAlwaysAnswered)
{
	startField();
	auto * hero = findHeroByOwner(aiPlayer);
	ASSERT_TRUE(hero);
	const JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
	hero->replaceCapturedPrimaryGrowthRules(newHorizonsHeroes::resolveHeroRules(rules, hero->getHeroClassID()));
	openChoice(*hero, QueryID(15), HeroChoiceKind::CHAMPION_CLASS);
	authority.controller->heroChoicePending(hero);
	ASSERT_EQ(answersTo(QueryID(15)).size(), 1u);
	EXPECT_EQ(answersTo(QueryID(15)).front(), championClassAI::choose(*hero));
	authority.accepts = [](const CPackForServer &) { return false; };
	ASSERT_TRUE(authority.settle());
	EXPECT_EQ(answersTo(QueryID(15)).back(), 0) << "a refused answer is followed by the first class";
}

TEST_F(HorizonsAIController, garrisonSwapIsOnlySentWhenTheArmiesCanMerge)
{
	const auto creature = [](const char * name) { return CreatureID(CreatureID::decode(name)); };
	TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
	map.size(36).playerActive(aiPlayer).playerActive(aiOpponent)
		.town({8,10,0}, FactionID::CASTLE, aiPlayer)
		.townGarrison({{creature("core:pikeman"), 5}, {creature("core:archer"), 5}, {creature("core:griffin"), 5},
			{creature("core:swordsman"), 5}, {creature("core:monk"), 5}, {creature("core:cavalier"), 5}, {creature("core:angel"), 1}})
		.hero({18,18,0}, HeroTypeID(0), aiPlayer)
		.heroGarrison({{creature("core:centaur"), 5}, {creature("core:dwarf"), 5}, {creature("core:woodElf"), 5},
			{creature("core:pegasus"), 5}, {creature("core:dendroidGuard"), 5}, {creature("core:unicorn"), 5}, {creature("core:greenDragon"), 1}})
		.town({31,31,0}, FactionID::CASTLE, aiOpponent).townGarrison({});
	start(std::move(map));
	auto * hero = findHeroByOwner(aiPlayer);
	auto * town = expectAt<CGTownInstance>({8,10,0});
	ASSERT_TRUE(hero && town);
	ASSERT_EQ(hero->stacksCount(), 7u);
	ASSERT_EQ(town->stacksCount(), 7u);
	EXPECT_FALSE(horizons::canSwapGarrisonHero(*callback, *town)) << "no hero is in the town";
	ChangeObjPos placement;
	placement.objid = hero->id;
	placement.nPos = town->visitablePos();
	placement.initiator = aiPlayer;
	gameState()->apply(placement);
	town->setVisitingHero(hero);
	// Fourteen different stacks cannot share seven slots: the server refuses this swap.
	ASSERT_FALSE(hero->canBeMergedWith(*town));
	EXPECT_FALSE(horizons::canSwapGarrisonHero(*callback, *town));

	authority.controller->yourTurn(QueryID::NONE);
	ASSERT_TRUE(authority.settle());
	EXPECT_TRUE(authority.sent<GarrisonHeroSwap>().empty());
	EXPECT_EQ(authority.sent<EndTurn>().size(), 1u);

	while(town->stacksCount())
		town->eraseStack(town->Slots().begin()->first);
	EXPECT_TRUE(horizons::canSwapGarrisonHero(*callback, *town));
}
}
