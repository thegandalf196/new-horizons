/* AIStatusRequestBarrierTest.cpp, part of VCMI engine; GPL v2.0 or later. */
#include "StdInc.h"
#include "../../mock/TinyMapGameTest.h"
#include "AI/Nullkiller2/AIGateway.h"
#include "lib/GameLibrary.h"
#include "lib/callback/CCallback.h"
#include "lib/callback/IClient.h"
#include "lib/networkPacks/PacksForClient.h"
#include "lib/networkPacks/PacksForServer.h"
#include "lib/serializer/CTypeList.h"

#include <atomic>
#include <chrono>
#include <future>
#include <thread>

// A battle ends through a battle interface's request, not through the adventure AI's own one.
// The authority then ends the visit and the movement (HeroVisit, PlayerBlocked) and only after
// that offers the level-up it deferred, before answering that request. In AI-only games the AI
// saw itself free between those notifications and sent its next command, which the authority
// refused behind the level-up and broadcast as "has to answer queries before attempting any
// further actions". waitTillFree must wait for every earlier answer and then recheck.
namespace
{
constexpr PlayerColor PLAYER(0);
constexpr PlayerColor OPPONENT(1);
constexpr int BATTLE_ACTION_REQUEST = 41;

class BattleEndClient final : public IClient
{
public:
	std::atomic<bool> battleActionUnanswered{true};
	std::atomic<int> barrierPolls{0};
	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor,
		const BattleID &, const BattleStateInfoForRetreat &) override { return std::nullopt; }
	int sendRequest(const CPackForServer &, PlayerColor, bool) override
	{
		throw std::runtime_error("The barrier fixture sends no requests");
	}
	int nextRequestID() override { return BATTLE_ACTION_REQUEST + 1; }
	bool awaitsRequestsBefore(int requestID) override
	{
		++barrierPolls;
		return battleActionUnanswered && BATTLE_ACTION_REQUEST < requestID;
	}
};

class AIStatusRequestBarrierTest : public TinyMapGameTest
{
protected:
	BattleEndClient client;
	std::shared_ptr<CCallback> callback;
	std::unique_ptr<NK2AI::AIGateway> gateway;
	Services * gameServices() override { return LIBRARY; }
	void TearDown() override
	{
		if(gateway)
			gateway->finish();
		gateway.reset();
		callback.reset();
		TinyMapGameTest::TearDown();
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PLAYER).playerActive(OPPONENT)
			.hero({8, 8, 0}, HeroTypeID(0), PLAYER).hero({30, 30, 0}, HeroTypeID(2), OPPONENT);
		startWithMap(std::move(builder));
		callback = makeCallback(PLAYER, &client);
		gateway = std::make_unique<NK2AI::AIGateway>();
		gateway->initGameInterface(std::shared_ptr<Environment>(), callback);
		gateway->status.startedTurn();
	}
	template<typename Pack> void answer(const Pack & reply, int requestID)
	{
		gateway->requestSent(&reply, requestID);
		PackageApplied applied(PLAYER, requestID, CTypeList::getInstance().getTypeID<Pack>(nullptr), true);
		gateway->requestRealized(&applied);
	}
};
}

TEST_F(AIStatusRequestBarrierTest, WaitsForTheBattleRequestAnswerAndTheLevelUpOfferedBeforeIt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	// BattleEnded, HeroVisit and PlayerBlocked already arrived: status alone reports free.
	auto waiting = std::async(std::launch::async, [this]() { gateway->status.waitTillFree(); });
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while(client.barrierPolls == 0 && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	ASSERT_GT(client.barrierPolls.load(), 0) << "waitTillFree acted without waiting for earlier answers";
	EXPECT_EQ(waiting.wait_for(std::chrono::milliseconds(20)), std::future_status::timeout);

	// The deferred level-up precedes the battle request's answer on the connection.
	const QueryID levelUp(7);
	gateway->status.addQuery(levelUp, "Deferred battle level-up");
	client.battleActionUnanswered = false;
	EXPECT_EQ(waiting.wait_for(std::chrono::milliseconds(50)), std::future_status::timeout)
		<< "waitTillFree returned while the level-up was unanswered";

	answer(QueryReply(levelUp, 0), BATTLE_ACTION_REQUEST + 1);
	ASSERT_EQ(waiting.wait_for(std::chrono::seconds(5)), std::future_status::ready);
	waiting.get();
	EXPECT_EQ(gateway->status.getQueriesCount(), 0);
}

TEST_F(AIStatusRequestBarrierTest, ReturnsAtOnceWhenNoEarlierRequestIsUnanswered)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	client.battleActionUnanswered = false;
	auto waiting = std::async(std::launch::async, [this]() { gateway->status.waitTillFree(); });
	ASSERT_EQ(waiting.wait_for(std::chrono::seconds(5)), std::future_status::ready);
	waiting.get();
}

TEST_F(AIStatusRequestBarrierTest, EveryQueryReplyPackReleasesItsQuery)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	client.battleActionUnanswered = false;
	HeroMasteryReply mastery;
	mastery.qid = QueryID(3);
	HeroCommandEnhancementReply command;
	command.qid = QueryID(4);
	gateway->status.addQuery(mastery.qid, "Post-Expert mastery choice");
	gateway->status.addQuery(command.qid, "Command enhancement choice");
	answer(mastery, 20);
	answer(command, 21);
	EXPECT_EQ(gateway->status.getQueriesCount(), 0);
}
