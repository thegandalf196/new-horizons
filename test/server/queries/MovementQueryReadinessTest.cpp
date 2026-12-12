/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../../OriginalDataRequirement.h"
#include "../../mock/GameHandlerTestServer.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/queries/CQuery.h"
#include "../../../server/queries/IQueryStackListener.h"
#include "../../../server/queries/MapQueries.h"
#include "../../../server/queries/QueriesProcessor.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClient.h"

namespace
{
class MovementReadinessServer final : public GameHandlerTestServer
{
public:
	std::vector<std::pair<PlayerColor, bool>> blocks;
	std::function<void(const PlayerBlocked &)> observe;

	void applyPack(CPackForClient & pack) override
	{
		if(const auto * block = dynamic_cast<const PlayerBlocked *>(&pack);
			block && block->reason == PlayerBlocked::ONGOING_MOVEMENT)
		{
			blocks.emplace_back(block->player, block->startOrEnd == PlayerBlocked::BLOCKADE_STARTED);
			if(observe)
				observe(*block);
		}
		GameHandlerTestServer::applyPack(pack);
	}
};

class ReadinessListener final : public IQueryStackListener
{
public:
	std::function<void(PlayerColor)> changed;
	void onQueryStackChanged(PlayerColor player) override
	{
		if(changed)
			changed(player);
	}
};

class ReadinessQuery final : public CQuery
{
public:
	std::function<void(PlayerColor)> removed;
	bool popWhenExposed = false;
	std::function<void()> exposed;

	ReadinessQuery(CGameHandler * handler, std::initializer_list<PlayerColor> affected)
		: CQuery(handler, QueryType::Generic)
	{
		for(const auto player : affected)
			addPlayer(player);
	}

	void onRemoval(PlayerColor player) override
	{
		if(removed)
			removed(player);
	}

	void onExposure(QueryPtr) override
	{
		if(exposed)
			exposed();
		if(popWhenExposed)
			owner->popIfTop(*this);
	}
};

class MovementQueryReadinessTest : public vcmiTestData::OriginalDataTest
{
protected:
	const PlayerColor red{0};
	const PlayerColor blue{1};
	MovementReadinessServer server;
	CGameHandler handler{server};
	QueriesProcessor & queries = *handler.queries;
	CGHeroInstance hero{nullptr};
	ReadinessListener listener;

	void SetUp() override
	{
		hero.tempOwner = red;
		queries.setListener(&listener);
	}

	std::shared_ptr<CHeroMovementQuery> movement()
	{
		auto query = std::make_shared<CHeroMovementQuery>(&handler, TryMoveHero{}, &hero, false);
		queries.addQuery(query);
		return query;
	}

	std::shared_ptr<ReadinessQuery> dialog(PlayerColor player)
	{
		return std::make_shared<ReadinessQuery>(&handler, std::initializer_list<PlayerColor>{player});
	}

	size_t unblocks() const
	{
		return std::ranges::count(server.blocks, false, &std::pair<PlayerColor, bool>::second);
	}
};
}

TEST_F(MovementQueryReadinessTest, NoPromptUnblocksOnceAfterListenerFinishes)
{
	auto move = movement();
	bool listenerFinished = false;
	listener.changed = [&](PlayerColor) { listenerFinished = true; };
	server.observe = [&](const PlayerBlocked & pack)
	{
		if(pack.startOrEnd == PlayerBlocked::BLOCKADE_ENDED)
		{
			EXPECT_TRUE(listenerFinished);
			EXPECT_EQ(queries.topQuery(red), nullptr);
		}
	};
	queries.popIfTop(move);
	EXPECT_EQ(unblocks(), 1u);
	queries.completeMovementNotifications();
	EXPECT_EQ(unblocks(), 1u);
}

TEST_F(MovementQueryReadinessTest, ListenerFollowUpDialogKeepsMovementBlockedUntilAnswered)
{
	auto move = movement();
	auto levelUp = dialog(red);
	bool offerPending = true;
	listener.changed = [&](PlayerColor player)
	{
		if(offerPending && !queries.topQuery(player))
		{
			offerPending = false;
			queries.addQuery(levelUp);
		}
	};
	queries.popIfTop(move);
	EXPECT_EQ(queries.topQuery(red), levelUp);
	EXPECT_EQ(unblocks(), 0u);
	queries.popIfTop(levelUp);
	EXPECT_EQ(queries.topQuery(red), nullptr);
	EXPECT_EQ(unblocks(), 1u);
}

TEST_F(MovementQueryReadinessTest, ChainedLevelAndMasteryPromptsKeepOneReadinessTransition)
{
	auto move = movement();
	auto first = dialog(red);
	auto second = dialog(red);
	std::vector<QueryPtr> offers{second, first};
	listener.changed = [&](PlayerColor player)
	{
		if(!queries.topQuery(player) && !offers.empty())
		{
			auto next = offers.back();
			offers.pop_back();
			queries.addQuery(next);
		}
	};
	queries.popQuery(move);
	ASSERT_EQ(queries.topQuery(red), first);
	EXPECT_EQ(unblocks(), 0u);
	queries.popQuery(first);
	ASSERT_EQ(queries.topQuery(red), second);
	EXPECT_EQ(unblocks(), 0u);
	queries.popQuery(second);
	EXPECT_EQ(unblocks(), 1u);
}

TEST_F(MovementQueryReadinessTest, ReentrantListenerRemovalFinishesBeforeReadinessCallback)
{
	auto move = movement();
	bool entered = false;
	bool listenerFinished = false;
	listener.changed = [&](PlayerColor player)
	{
		if(entered || queries.topQuery(player))
			return;
		entered = true;
		auto prompt = dialog(player);
		queries.addQuery(prompt);
		queries.popQuery(prompt);
		EXPECT_EQ(unblocks(), 0u);
		listenerFinished = true;
	};
	server.observe = [&](const PlayerBlocked & pack)
	{
		if(pack.startOrEnd == PlayerBlocked::BLOCKADE_ENDED)
		{
			EXPECT_TRUE(listenerFinished);
		}
	};
	queries.popIfTop(move);
	EXPECT_EQ(unblocks(), 1u);
}

TEST_F(MovementQueryReadinessTest, NestedExposureRemovesTheVisitBeforeReadiness)
{
	auto move = movement();
	auto visit = dialog(red);
	visit->popWhenExposed = true;
	auto prompt = dialog(red);
	queries.addQuery(visit);
	queries.addQuery(prompt);
	queries.popQuery(prompt);
	EXPECT_EQ(queries.topQuery(red), nullptr);
	EXPECT_EQ(queries.countQuery(move), 0);
	EXPECT_EQ(queries.countQuery(visit), 0);
	EXPECT_EQ(unblocks(), 1u);
}

TEST_F(MovementQueryReadinessTest, ExposureFollowUpPromptKeepsTheParentVisitAndMovementBlocked)
{
	auto move = movement();
	auto visit = dialog(red);
	visit->popWhenExposed = true;
	auto first = dialog(red);
	auto followUp = dialog(red);
	bool added = false;
	visit->exposed = [&]
	{
		if(!added)
		{
			added = true;
			queries.addQuery(followUp);
		}
	};
	queries.addQuery(visit);
	queries.addQuery(first);
	queries.popQuery(first);
	EXPECT_EQ(queries.topQuery(red), followUp);
	EXPECT_EQ(queries.countQuery(move), 1);
	EXPECT_EQ(queries.countQuery(visit), 1);
	EXPECT_EQ(unblocks(), 0u);
	queries.popQuery(followUp);
	EXPECT_EQ(queries.topQuery(red), nullptr);
	EXPECT_EQ(unblocks(), 1u);
}

TEST_F(MovementQueryReadinessTest, MultiParticipantRemovalWaitsForTheOtherPlayersFollowUp)
{
	std::vector<PlayerColor> ready;
	auto shared = std::make_shared<ReadinessQuery>(&handler, std::initializer_list<PlayerColor>{red, blue});
	shared->removed = [&](PlayerColor player)
	{
		queries.deferMovementEnd(player, [&, player] { ready.push_back(player); });
	};
	queries.addQuery(shared);
	auto followUp = dialog(red);
	bool added = false;
	listener.changed = [&](PlayerColor player)
	{
		if(player == blue && !added)
		{
			EXPECT_TRUE(ready.empty());
			added = true;
			queries.addQuery(followUp);
		}
	};
	queries.popQuery(shared);
	EXPECT_EQ(ready, std::vector<PlayerColor>{blue});
	EXPECT_EQ(queries.topQuery(red), followUp);
	queries.popQuery(followUp);
	EXPECT_EQ(ready, (std::vector<PlayerColor>{blue, red}));
}

TEST_F(MovementQueryReadinessTest, NewMovementCancelsTheOlderDeferredEnd)
{
	auto first = movement();
	auto prompt = dialog(red);
	bool added = false;
	listener.changed = [&](PlayerColor player)
	{
		if(!added && !queries.topQuery(player))
		{
			added = true;
			queries.addQuery(prompt);
		}
	};
	queries.popQuery(first);
	EXPECT_EQ(unblocks(), 0u);
	auto second = movement();
	EXPECT_EQ(server.blocks.size(), 2u);
	EXPECT_EQ(unblocks(), 0u);
	queries.popQuery(second);
	EXPECT_EQ(unblocks(), 0u);
	queries.popQuery(prompt);
	EXPECT_EQ(unblocks(), 1u);
	EXPECT_EQ(server.blocks.size(), 3u);
}

TEST_F(MovementQueryReadinessTest, DiscardDoesNotPublishReadinessBeforeExplicitMutationCompletion)
{
	auto prompt = dialog(red);
	queries.addQuery(prompt);
	int completions = 0;
	queries.deferMovementEnd(red, [&] { ++completions; });
	queries.discardQuery(prompt);
	EXPECT_EQ(completions, 0);
	EXPECT_EQ(queries.topQuery(red), nullptr);
	queries.completeMovementNotifications();
	EXPECT_EQ(completions, 1);
	queries.completeMovementNotifications();
	EXPECT_EQ(completions, 1);
}

TEST_F(MovementQueryReadinessTest, RequeuedNotificationRunsAfterItsDispatchingCallbackReturns)
{
	for(const auto initialPlayer : {red, blue})
	{
		bool insideFirst = false;
		int first = 0;
		int second = 0;
		queries.deferMovementEnd(initialPlayer, [&]
		{
			insideFirst = true;
			++first;
			queries.deferMovementEnd(red, [&]
			{
				EXPECT_FALSE(insideFirst);
				++second;
			});
			queries.completeMovementNotifications();
			EXPECT_EQ(second, 0);
			insideFirst = false;
		});
		queries.completeMovementNotifications();
		EXPECT_EQ(first, 1);
		EXPECT_EQ(second, 1);
		queries.completeMovementNotifications();
		EXPECT_EQ(second, 1);
	}
}

TEST_F(MovementQueryReadinessTest, OwnerTransferRestoresBothProgressionChainsBeforePublishingReadiness)
{
	auto previousOwnerPrompt = dialog(blue);
	auto currentOwnerPrompt = dialog(red);
	std::vector<PlayerColor> ready;
	queries.deferMovementEnd(red, [&] { ready.push_back(red); });
	queries.deferMovementEnd(blue, [&] { ready.push_back(blue); });
	queries.completeMovementNotifications([&]
	{
		// Restoring the previous owner can finish an inner query mutation while
		// the new owner's replacement offer has not yet entered its stack.
		queries.addQuery(previousOwnerPrompt);
		queries.completeMovementNotifications();
		EXPECT_TRUE(ready.empty());
		EXPECT_EQ(queries.topQuery(red), nullptr);
		queries.addQuery(currentOwnerPrompt);
		EXPECT_TRUE(ready.empty());
	});
	EXPECT_TRUE(ready.empty());
	EXPECT_EQ(queries.topQuery(blue), previousOwnerPrompt);
	EXPECT_EQ(queries.topQuery(red), currentOwnerPrompt);
	queries.popQuery(previousOwnerPrompt);
	EXPECT_EQ(ready, std::vector<PlayerColor>{blue});
	EXPECT_EQ(queries.topQuery(red), currentOwnerPrompt);
	queries.popQuery(currentOwnerPrompt);
	EXPECT_EQ(ready, (std::vector<PlayerColor>{blue, red}));
	queries.completeMovementNotifications();
	EXPECT_EQ(ready.size(), 2u);
}
