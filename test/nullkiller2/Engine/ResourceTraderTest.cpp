/*
 * ResourceTraderTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "AI/Nullkiller2/Engine/ResourceTrader.h"
#include "lib/battle/BattleAction.h"
#include "lib/callback/IClient.h"
#include "lib/networkPacks/PacksForServer.h"
#include "test/OriginalDataRequirement.h"

namespace
{
TResources resources(std::initializer_list<int> amounts)
{
	TResources result;
	size_t index = 0;
	for(const auto amount : amounts)
		result[index++] = amount;
	return result;
}

class TestMarket final : public IMarket
{
	int efficiency;

public:
	explicit TestMarket(int efficiency) : IMarket(nullptr), efficiency(efficiency) {}
	std::set<EMarketMode> availableModes() const override { return {EMarketMode::RESOURCE_RESOURCE}; }
	ObjectInstanceID getObjInstanceID() const override { return ObjectInstanceID(100 + efficiency); }
	int getMarketEfficiency() const override { return efficiency; }
};

class MockBuildAnalyzer final : public NK2AI::BuildAnalyzer
{
public:
	explicit MockBuildAnalyzer() : BuildAnalyzer(nullptr) {}
	MOCK_METHOD(bool, isGoldPressureOverMax, (), (const, override));
};

// Exercise the final CCallback's real trade packet without needing to run a server.
class TradeClient final : public IClient
{
	int sequence = 0;

	void observe(const CPackForServer & request)
	{
		const auto * trade = dynamic_cast<const TradeOnMarketplace *>(&request);
		ASSERT_NE(trade, nullptr);
		ASSERT_EQ(trade->r1.size(), 1u);
		ASSERT_EQ(trade->r2.size(), 1u);
		ASSERT_EQ(trade->val.size(), 1u);
		EXPECT_EQ(trade->heroId, ObjectInstanceID::NONE);
		submitted(trade->marketId, trade->mode, trade->r1.front(), trade->r2.front(), trade->val.front());
	}

public:
	MOCK_METHOD(void, submitted, (ObjectInstanceID, EMarketMode, TradeItemSell, TradeItemBuy, ui32));

	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &,
		const BattleStateInfoForRetreat &) override { return std::nullopt; }

	int sendRequest(const CPackForServer & request, PlayerColor player, bool) override
	{
		EXPECT_EQ(player, PlayerColor(0));
		observe(request);
		return ++sequence;
	}
};

using Nullkiller2_Engine_ResourceTrader = vcmiTestData::OriginalDataTest;
}

TEST_F(Nullkiller2_Engine_ResourceTrader, tradeHelper_crystalsToGold)
{
	const TResources missingNow01 = resources({0, 0, 0, 4000, 0, 0, 75000});
	const TResources missingNow02 = resources({0, 0, 0, 0, 0, 0, 10000});
	const TResources income = resources({2, 2, 2, 4000, 2, 2, 1000});
	const TResources freeAfterMissingTotal = resources({1000, 1000, 1000, 0, 1002, 1000, 0});

	MockBuildAnalyzer ba;
	EXPECT_CALL(ba, isGoldPressureOverMax()).Times(0);
	TestMarket m01(1);
	TestMarket m20(20); // maxes out at 0.5 effectiveness anyway after 9 castles
	TradeClient client;
	CCallback cc(nullptr, PlayerColor(0), &client);

	// Case: sells 50% of crystals
	EXPECT_CALL(client, submitted(m01.getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, TradeItemSell(GameResID(4)), TradeItemBuy(GameResID(6)), 501)).Times(1);
	EXPECT_TRUE(NK2AI::ResourceTrader::tradeHelper(NK2AI::ResourceTrader::EXPENDABLE_BULK_RATIO, m01, missingNow01, income, freeAfterMissingTotal, ba, cc));

	// Case: only 200 crystals because that's enough for getting the desired goal
	EXPECT_CALL(client, submitted(m01.getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, TradeItemSell(GameResID(4)), TradeItemBuy(GameResID(6)), 200)).Times(1);
	EXPECT_TRUE(NK2AI::ResourceTrader::tradeHelper(NK2AI::ResourceTrader::EXPENDABLE_BULK_RATIO, m01, missingNow02, income, freeAfterMissingTotal, ba, cc));

	// Case: only 40 crystals because that's enough for getting the desired goal
	EXPECT_CALL(client, submitted(m20.getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, TradeItemSell(GameResID(4)), TradeItemBuy(GameResID(6)), 40)).Times(1);
	EXPECT_TRUE(NK2AI::ResourceTrader::tradeHelper(NK2AI::ResourceTrader::EXPENDABLE_BULK_RATIO, m20, missingNow02, income, freeAfterMissingTotal, ba, cc));
}

TEST_F(Nullkiller2_Engine_ResourceTrader, tradeHelper_goldToGems)
{
	const TResources missingNow01 = resources({0, 0, 0, 4000, 0, 200, 0});
	const TResources missingNow02 = resources({0, 0, 0, 4000, 0, 4, 0});
	const TResources income = resources({2, 2, 2, 4000, 2, 2, 1000});
	const TResources freeAfterMissingTotal = resources({100, 100, 100, 0, 0, 0, 100000});

	MockBuildAnalyzer ba;
	EXPECT_CALL(ba, isGoldPressureOverMax()).Times(3).WillRepeatedly(testing::Return(false));
	TestMarket m(1);
	TestMarket m20(20); // maxes out at 0.5 effectiveness anyway after 9 castles
	TradeClient client;
	CCallback cc(nullptr, PlayerColor(0), &client);

	// Case: sells 50% of gold
	EXPECT_CALL(client, submitted(m.getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, TradeItemSell(GameResID(6)), TradeItemBuy(GameResID(5)), 50000)).Times(1);
	EXPECT_TRUE(NK2AI::ResourceTrader::tradeHelper(NK2AI::ResourceTrader::EXPENDABLE_BULK_RATIO, m, missingNow01, income, freeAfterMissingTotal, ba, cc));

	// Case: only 20,000 gold because that's enough for getting the desired goal
	EXPECT_CALL(client, submitted(m.getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, TradeItemSell(GameResID(6)), TradeItemBuy(GameResID(5)), 20000)).Times(1);
	EXPECT_TRUE(NK2AI::ResourceTrader::tradeHelper(NK2AI::ResourceTrader::EXPENDABLE_BULK_RATIO, m, missingNow02, income, freeAfterMissingTotal, ba, cc));

	// Case: only 4,000 gold because that's enough for getting the desired goal
	EXPECT_CALL(client, submitted(m20.getObjInstanceID(), EMarketMode::RESOURCE_RESOURCE, TradeItemSell(GameResID(6)), TradeItemBuy(GameResID(5)), 4000)).Times(1);
	EXPECT_TRUE(NK2AI::ResourceTrader::tradeHelper(NK2AI::ResourceTrader::EXPENDABLE_BULK_RATIO, m20, missingNow02, income, freeAfterMissingTotal, ba, cc));
}

TEST_F(Nullkiller2_Engine_ResourceTrader, goldPressureProtectsTheOnlyAvailableSaleResource)
{
	MockBuildAnalyzer analyzer;
	EXPECT_CALL(analyzer, isGoldPressureOverMax()).WillOnce(testing::Return(true));
	TestMarket market(1);
	TradeClient client;
	CCallback callback(nullptr, PlayerColor(0), &client);
	EXPECT_CALL(client, submitted(testing::_, testing::_, testing::_, testing::_, testing::_)).Times(0);
	const auto missing = resources({0, 0, 0, 0, 0, 4, 0});
	const auto income = resources({0, 0, 0, 0, 0, 0, 1000});
	const auto expendable = resources({0, 0, 0, 0, 0, 0, 100000});
	EXPECT_FALSE(NK2AI::ResourceTrader::tradeHelper(NK2AI::ResourceTrader::EXPENDABLE_BULK_RATIO,
		market, missing, income, expendable, analyzer, callback));
}
