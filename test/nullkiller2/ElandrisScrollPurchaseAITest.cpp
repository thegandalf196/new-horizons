/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Nullkiller2 buys House of Wisdom scrolls at Elandris's legal, discounted price.
#include "StdInc.h"
#include "nullkiller2/NullkillerTest.h"
#include "AI/Nullkiller2/AIUtility.h"
#include "AI/Nullkiller2/Engine/Nullkiller.h"
#include "AI/Nullkiller2/Engine/PriorityEvaluator.h"
#include "lib/CPlayerState.h"
#include "lib/GameLibrary.h"
#include "lib/callback/IClient.h"
#include "lib/gameState/CGameState.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGMarket.h"
#include "lib/mapObjects/CGTownInstance.h"
#include "lib/mapObjects/HouseOfWisdomStock.h"
#include "lib/modding/CModHandler.h"
#include "lib/networkPacks/PacksForClient.h"
#include "lib/networkPacks/PacksForServer.h"
#include "lib/serializer/CMemorySerializer.h"
#include "mock/GameHandlerTestServer.h"
#include "server/CGameHandler.h"

namespace
{
const PlayerColor ELANDRIS_PLAYER(0);

class ScrollTradeLoopback final : public IClient
{
	CGameHandler & handler;
	int requestId = 0;
public:
	std::vector<TradeOnMarketplace> trades;
	explicit ScrollTradeLoopback(CGameHandler & handler) : handler(handler) {}
	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor,
		const BattleID &, const BattleStateInfoForRetreat &) override { return std::nullopt; }
	int sendRequest(const CPackForServer & request, PlayerColor player, bool) override
	{
		if(const auto * trade = dynamic_cast<const TradeOnMarketplace *>(&request))
			trades.push_back(*trade);
		auto incoming = CMemorySerializer::deepCopy(request);
		incoming->player = player;
		incoming->requestID = ++requestId;
		handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, *incoming);
		return requestId;
	}
};

class ElandrisScrollPurchaseAITest : public NullkillerTest
{
protected:
	CGHeroInstance * elandris = nullptr;
	CGHeroInstance * other = nullptr;
	CGTownInstance * town = nullptr;
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;
	std::unique_ptr<ScrollTradeLoopback> client;
	std::unique_ptr<NK2AI::AIGateway> gateway;
	Services * gameServices() override { return LIBRARY; }
	void SetUp() override
	{
		NullkillerTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}
	void configurePlayer(PlayerSettings & settings) const override
	{
		settings.connectedPlayerIDs.clear();
	}
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		heroes.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(ELANDRIS_PLAYER)
			.town({12, 12, 0}, FactionID::CONFLUX, ELANDRIS_PLAYER)
			.hero({30, 30, 0}, HeroTypeID(HeroTypeID::decode("core:gelare")), ELANDRIS_PLAYER).heroGarrison({{CreatureID(0), 1}})
			.hero({30, 26, 0}, HeroTypeID(0), ELANDRIS_PLAYER).heroGarrison({{CreatureID(0), 1}});
		startWithMap(std::move(builder));
		elandris = findHeroAt({30, 30, 0});
		other = findHeroAt({30, 26, 0});
		town = findFirst<CGTownInstance>();
		ASSERT_TRUE(elandris && other && town);
		town->addBuilding(BuildingID::SPECIAL_2);
		ASSERT_TRUE(newHorizonsHouseOfWisdom::active(town, gameState()->getMagicRules()));
		server = std::make_unique<GameHandlerTestServer>(gameState(), ELANDRIS_PLAYER);
		handler = std::make_unique<CGameHandler>(*server, gameState());
		gameState()->actingPlayers.insert(ELANDRIS_PLAYER);
		client = std::make_unique<ScrollTradeLoopback>(*handler);
		gateway = makeGateway(ELANDRIS_PLAYER, client.get());
	}
	void visit(CGHeroInstance * hero)
	{
		town->setVisitingHero(hero);
		hero->setAnchorPos(hero->convertFromVisitablePos(town->visitablePos()));
	}
	/// Applied to the state directly: a server resource pack would also run the victory check,
	/// which ends this one-player scenario and its acting turn.
	void setGold(TResource gold)
	{
		SetResources resources;
		resources.mode = ChangeValueMode::ABSOLUTE;
		resources.player = ELANDRIS_PLAYER;
		resources.res[EGameResID::GOLD] = gold;
		gameState()->apply(resources);
	}
};
}

TEST_F(ElandrisScrollPurchaseAITest, BuysAtTheDiscountedQuoteThatOtherHeroesCannotAfford)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	elandris->level = 20;
	// The scroll Elandris can afford with the least Gold, priced below every full price in stock.
	SpellID spell;
	TResource discounted = std::numeric_limits<TResource>::max();
	TResource cheapestFull = std::numeric_limits<TResource>::max();
	for(const auto & offer : town->availableItemsIds(EMarketMode::RESOURCE_SKILL))
	{
		const auto candidate = offer.as<SpellID>();
		cheapestFull = std::min(cheapestFull, newHorizonsHouseOfWisdom::price(candidate)[EGameResID::GOLD]);
		const auto cost = newHorizonsHouseOfWisdom::scrollQuote(candidate, elandris).cost[EGameResID::GOLD];
		if(cost < discounted)
			std::tie(spell, discounted) = std::pair{candidate, cost};
	}
	const auto full = newHorizonsHouseOfWisdom::price(spell)[EGameResID::GOLD];
	ASSERT_EQ(discounted, full * 30 / 100);
	ASSERT_LT(discounted, cheapestFull);

	// The planner values the House at each hero's own price of its first offer.
	const auto front = town->availableItemsIds(EMarketMode::RESOURCE_SKILL).front().as<SpellID>();
	NK2AI::RewardEvaluator evaluator(gateway->nullkiller.get());
	EXPECT_EQ(evaluator.getGoldCost(town, elandris, elandris),
		newHorizonsHouseOfWisdom::scrollQuote(front, elandris).cost[EGameResID::GOLD]);
	EXPECT_EQ(evaluator.getGoldCost(town, other, other), newHorizonsHouseOfWisdom::price(front)[EGameResID::GOLD]);
	EXPECT_LT(newHorizonsHouseOfWisdom::scrollQuote(front, elandris).cost[EGameResID::GOLD],
		newHorizonsHouseOfWisdom::price(front)[EGameResID::GOLD]);

	// With only the discounted price in the treasury, the other hero buys nothing.
	setGold(discounted);
	visit(other);
	ResourceSet available = gameState()->getPlayerState(ELANDRIS_PLAYER)->resources;
	gateway->purchaseTownArtifacts(town, NK2AI::HeroPtr(other, gateway->cc.get()), available);
	EXPECT_TRUE(client->trades.empty());
	town->setVisitingHero(nullptr);

	// Elandris submits a legal trade that the server accepts at exactly that price.
	visit(elandris);
	available = gameState()->getPlayerState(ELANDRIS_PLAYER)->resources;
	gateway->purchaseTownArtifacts(town, NK2AI::HeroPtr(elandris, gateway->cc.get()), available);
	ASSERT_EQ(client->trades.size(), 1u);
	EXPECT_EQ(client->trades.front().heroId, elandris->id);
	EXPECT_TRUE(elandris->hasScroll(spell, false));
	EXPECT_EQ(gameState()->getPlayerState(ELANDRIS_PLAYER)->resources[EGameResID::GOLD], 0);
	EXPECT_TRUE(available.empty());
}
