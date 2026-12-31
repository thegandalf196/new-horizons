/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "battles/FullGameSnapshotTypes.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"

#include "../../lib/GameConstants.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CRewardableObject.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../server/CGameHandler.h"

namespace siegeWorkshopTest
{
/// Keeps what the simulation tells the players, and counts what would open or stock a shop.
class ListeningServer : public GameHandlerTestServer
{
public:
	std::vector<std::string> messages;
	int shopPacks = 0;

	using GameHandlerTestServer::GameHandlerTestServer;

	void applyPack(CPackForClient & pack) override
	{
		if(const auto * window = dynamic_cast<const InfoWindow *>(&pack))
			messages.push_back(window->text.toString(LIBRARY->generaltexth.get()));
		if(dynamic_cast<const SetAvailableCreatures *>(&pack) || dynamic_cast<const OpenWindow *>(&pack) || dynamic_cast<const BlockingDialog *>(&pack))
			++shopPacks;
		GameHandlerTestServer::applyPack(pack);
	}
};

class SiegeWorkshopTest : public TinyMapGameTest
{
protected:
	static inline const PlayerColor player{0};
	std::unique_ptr<ListeningServer> server;
	std::unique_ptr<CGameHandler> handler;
	CGHeroInstance * hero = nullptr;
	CGHeroInstance * other = nullptr;

	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons";
	}

	/// The map names its objects by the number of the original game, as every older map does.
	void begin()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(player)
			.hero({30, 30, 0}, HeroTypeID(HeroTypeID::decode("core:christian")), player)
			.hero({30, 24, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), player)
			.plainObject({12, 12, 0}, Obj::WAR_MACHINE_FACTORY)
			.plainObject({20, 12, 0}, Obj::WAR_MACHINE_FACTORY);
		startWithMap(std::move(builder));
		hero = findHeroAt({30, 30, 0});
		other = findHeroAt({30, 24, 0});
		ASSERT_TRUE(hero && other);
		server = std::make_unique<ListeningServer>(gameState(), player);
		handler = std::make_unique<CGameHandler>(*server, gameState());
	}

	std::vector<CRewardableObject *> workshops() const
	{
		auto result = findAll<CRewardableObject>();
		vstd::erase_if(result, [](const CRewardableObject * object) { return object->ID != Obj::WAR_MACHINE_FACTORY; });
		return result;
	}

	/// Siege and Supply as the battle and the hero window read them.
	static std::pair<int, int> ratings(const CGHeroInstance & visitor)
	{
		const auto capabilities = visitor.getSiegeCapabilities();
		return capabilities ? std::pair(capabilities->siegeRating, capabilities->supplyRating) : std::pair(-1, -1);
	}

	static std::pair<int, int> trained(std::pair<int, int> before, int visits)
	{
		return {before.first + 20 * visits, before.second + 20 * visits};
	}
};

TEST_F(SiegeWorkshopTest, EachWorkshopTrainsEachHeroOnceInSiegeAndSupply)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto places = workshops();
	ASSERT_EQ(places.size(), 2u);
	const auto before = ratings(*hero);
	const auto otherBefore = ratings(*other);
	ASSERT_GE(before.first, 0);

	handler->objectVisited(places[0], hero);
	EXPECT_EQ(ratings(*hero), trained(before, 1));
	EXPECT_TRUE(places[0]->wasVisited(hero));
	EXPECT_FALSE(places[0]->wasVisited(other));
	EXPECT_EQ(ratings(*other), otherBefore);

	for(int day = 0; day < 8; ++day)
		handler->onNewTurn();
	handler->objectVisited(places[0], hero);
	EXPECT_EQ(ratings(*hero), trained(before, 1)) << "neither at once nor in a later week";

	handler->objectVisited(places[0], other);
	EXPECT_EQ(ratings(*other), trained(otherBefore, 1));
	handler->objectVisited(places[1], hero);
	EXPECT_EQ(ratings(*hero), trained(before, 2));
}

TEST_F(SiegeWorkshopTest, SellsNothingAndSaysWhatItGave)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	for(const auto * dwelling : findAll<CGDwelling>())
		EXPECT_NE(dwelling->ID, Obj::WAR_MACHINE_FACTORY);
	const auto places = workshops();
	ASSERT_EQ(places.size(), 2u);
	const auto text = [](const MetaString & message) { return message.toString(LIBRARY->generaltexth.get()); };
	EXPECT_EQ(text(places[0]->getObjectName()), "Siege Workshop");
	const CGObjectInstance & object = *places[0];
	const auto unvisited = text(object.getHoverText(hero));

	handler->objectVisited(places[0], hero);
	ASSERT_EQ(server->messages.size(), 1u);
	EXPECT_NE(server->messages[0].find("Siege and Supply by 20 each"), std::string::npos);
	handler->objectVisited(places[0], hero);
	ASSERT_EQ(server->messages.size(), 2u);
	EXPECT_NE(server->messages[1].find("already received training"), std::string::npos);
	EXPECT_EQ(server->shopPacks, 0);
	EXPECT_NE(text(object.getHoverText(hero)), unvisited);
	EXPECT_EQ(text(object.getHoverText(other)), unvisited);
}

TEST_F(SiegeWorkshopTest, ASavedHeroKeepsTheTrainingAndTheVisit)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto places = workshops();
	ASSERT_EQ(places.size(), 2u);
	const auto before = ratings(*hero);
	handler->objectVisited(places[0], hero);
	const auto restored = CMemorySerializer::deepCopy(*hero, gameState().get());
	// A copy outside the world has its bonuses only in the list that the save holds.
	const auto kept = [&](BonusType type)
	{
		int total = 0;
		for(const auto & bonus : restored->getExportedBonusList())
			if(bonus->type == type && bonus->duration == BonusDuration::PERMANENT)
				total += bonus->val;
		return total;
	};
	EXPECT_EQ(kept(BonusType::SIEGE_RATING), 20);
	EXPECT_EQ(kept(BonusType::SUPPLY_RATING), 20);
	EXPECT_TRUE(places[0]->wasVisited(restored.get()));
	EXPECT_FALSE(places[1]->wasVisited(restored.get()));
	EXPECT_EQ(ratings(*hero), trained(before, 1));
}
}
