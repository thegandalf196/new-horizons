/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/UnitEnvironmentQueries.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/Limiters.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/artifact/CartStores.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/ArtifactLocation.h"
#include "../../lib/networkPacks/CartStoresPacks.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/ESerializationVersion.h"
#include "../../server/CGameHandler.h"
#include "../../server/CartStoresTransactions.h"

namespace
{
const PlayerColor CART_PLAYER(0);
ArtifactID cartArtifact(const char * key) { return ArtifactID(ArtifactID::decode(key)); }

class NewHorizonsCartStores : public TinyMapGameTest
{
protected:
	CGHeroInstance * first = nullptr;
	CGHeroInstance * second = nullptr;
	CGTownInstance * town = nullptr;
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;

	Services * gameServices() override { return LIBRARY; }

	void start(FactionID faction = FactionID::CASTLE)
	{
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(CART_PLAYER)
			.town({12, 12, 0}, faction, CART_PLAYER)
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), CART_PLAYER)
			.hero({6, 5, 0}, HeroTypeID(HeroTypeID::decode("core:ryland")), CART_PLAYER);
		startWithMap(std::move(builder));
		first = findHeroAt({5, 5, 0});
		second = findHeroAt({6, 5, 0});
		town = findFirst<CGTownInstance>();
		ASSERT_NE(first, nullptr);
		ASSERT_NE(second, nullptr);
		ASSERT_NE(town, nullptr);
		server = std::make_unique<GameHandlerTestServer>(gameState(), CART_PLAYER);
		handler = std::make_unique<CGameHandler>(*server, gameState());
	}

	void equip(CGHeroInstance * hero, const char * key)
	{
		if(hero->getArt(ArtifactPosition::MACH2))
			handler->removeArtifact(ArtifactLocation(hero->id, ArtifactPosition::MACH2));
		ASSERT_TRUE(handler->giveHeroNewArtifact(hero, cartArtifact(key), ArtifactPosition::MACH2));
	}

	void setStores(CGHeroInstance * hero, int stores)
	{
		SetCartStores pack;
		pack.hero = hero->id;
		pack.artifact = newHorizonsCartStores::equippedCart(hero)->getId();
		pack.stores = static_cast<int8_t>(stores);
		handler->sendAndApply(pack);
	}

	int & gold() { return gameState()->getPlayerState(CART_PLAYER)->resources[EGameResID::GOLD]; }
};

std::vector<std::byte> writeCart(const CArtifactInstance & cart, ESerializationVersion version)
{
	CMemorySerializer memory;
	memory.oser.version = version;
	memory.oser & cart;
	return memory.extractBuffer();
}
}

TEST_F(NewHorizonsCartStores, NewCartIsFullAndTransferKeepsItsCount)
{
	ASSERT_NO_FATAL_FAILURE(start());
	ASSERT_NO_FATAL_FAILURE(equip(first, "new-horizons:royalSupplyWagon"));
	const auto * cart = newHorizonsCartStores::equippedCart(first);
	ASSERT_NE(cart, nullptr);
	EXPECT_EQ(cart->getSavedCartStores(), CArtifactInstance::FULL_CART_STORES);
	EXPECT_EQ(newHorizonsCartStores::maxCartStores(first), 3);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 3);
	setStores(first, 1);
	handler->heroExchange(first->id, second->id);
	ASSERT_TRUE(handler->moveArtifact(CART_PLAYER, ArtifactLocation(first->id, ArtifactPosition::MACH2),
		ArtifactLocation(second->id, ArtifactPosition::MACH2)));
	EXPECT_EQ(newHorizonsCartStores::equippedCart(second), cart);
	EXPECT_EQ(newHorizonsCartStores::cartStores(second), 1);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 0);
	// Stores belong to equipped Carts only; a Tent or a Ballista has none.
	EXPECT_FALSE(newHorizonsCartStores::isCart(cartArtifact("new-horizons:hospitallerPavilion").toArtifact()));
	EXPECT_FALSE(newHorizonsCartStores::isCart(ArtifactID(ArtifactID::BALLISTA).toArtifact()));
}

TEST_F(NewHorizonsCartStores, EmptyCartKeepsAmmunitionButLosesOnlyTheFactionBenefit)
{
	ASSERT_NO_FATAL_FAILURE(start());
	ASSERT_NO_FATAL_FAILURE(equip(first, "new-horizons:royalSupplyWagon"));
	setStores(first, 1);
	EXPECT_EQ(newHorizonsCartEffects::activeFaction(first), FactionID::CASTLE);
	EXPECT_TRUE(newHorizonsCartEffects::equipped(first, FactionID::CASTLE));
	EXPECT_EQ(newHorizonsCartEffects::capture(first, 1).faction, FactionID::CASTLE);
	EXPECT_GT(newHorizonsCartEffects::wagonAddition(first, 100), 0);
	setStores(first, 0);
	EXPECT_FALSE(newHorizonsCartStores::hasCartStores(first));
	EXPECT_EQ(newHorizonsCartEffects::activeFaction(first), FactionID::NONE);
	EXPECT_FALSE(newHorizonsCartEffects::equipped(first, FactionID::CASTLE));
	EXPECT_EQ(newHorizonsCartEffects::capture(first, 1).faction, FactionID::NONE);
	EXPECT_EQ(newHorizonsCartEffects::wagonAddition(first, 100), 0);
	EXPECT_TRUE(battle::heroHasAmmoCartArtifact(first));
	// Without a Cart there is neither a faction nor a Store.
	EXPECT_EQ(newHorizonsCartEffects::activeFaction(second), FactionID::NONE);
	EXPECT_FALSE(newHorizonsCartEffects::equipped(second, FactionID::NONE));
}

TEST_F(NewHorizonsCartStores, EachBattleUsesOneStoreAndTheLastBattleKeepsTheBenefit)
{
	ASSERT_NO_FATAL_FAILURE(start());
	ASSERT_NO_FATAL_FAILURE(equip(first, "new-horizons:musterDrum"));
	ASSERT_NO_FATAL_FAILURE(equip(second, "core:ammoCart"));
	for(const int expected : {2, 1})
	{
		cartStoresTransactions::consumeAfterBattle(*handler, first, second);
		EXPECT_EQ(newHorizonsCartStores::cartStores(first), expected);
		EXPECT_EQ(newHorizonsCartStores::cartStores(second), expected);
	}
	// The battle fought with the last Store still has the benefit; consumption follows it.
	EXPECT_EQ(newHorizonsCartEffects::activeFaction(first), FactionID::STRONGHOLD);
	cartStoresTransactions::consumeAfterBattle(*handler, first, nullptr);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 0);
	EXPECT_EQ(newHorizonsCartEffects::activeFaction(first), FactionID::NONE);
	cartStoresTransactions::consumeAfterBattle(*handler, first, nullptr);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 0);
	EXPECT_EQ(newHorizonsCartStores::storesAfterBattle(first), 0);
	EXPECT_EQ(newHorizonsCartStores::storesAfterBattle(nullptr), std::nullopt);
}

TEST_F(NewHorizonsCartStores, RefillUsesTheValidatedPurchaseInAFriendlyBlacksmithTown)
{
	ASSERT_NO_FATAL_FAILURE(start());
	// A foreign Cart refills in this Castle town; Stores are not a local shop offer.
	ASSERT_NO_FATAL_FAILURE(equip(first, "new-horizons:musterDrum"));
	const auto drum = cartArtifact("new-horizons:musterDrum");
	setStores(first, 0);
	town->setVisitingHero(first);
	gold() = 10000;
	EXPECT_FALSE(handler->buyArtifact(first->id, drum)); // No Blacksmith yet.
	EXPECT_EQ(gold(), 10000);
	town->addBuilding(BuildingID::BLACKSMITH);
	gold() = 400;
	ASSERT_TRUE(handler->buyArtifact(first->id, drum)); // Pays for what it can afford.
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 1);
	EXPECT_EQ(gold(), 100);
	EXPECT_FALSE(handler->buyArtifact(first->id, drum));
	gold() = 10000;
	ASSERT_TRUE(handler->buyArtifact(first->id, drum));
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 3);
	EXPECT_EQ(gold(), 9400);
	EXPECT_FALSE(handler->buyArtifact(first->id, drum)); // Full.
	EXPECT_EQ(gold(), 9400);
	EXPECT_EQ(newHorizonsCartStores::equippedCart(first)->getTypeId(), drum);
	const auto quote = newHorizonsCartStores::refillQuote(first, 10000);
	EXPECT_EQ(quote.stores, 0);
	EXPECT_EQ(quote.gold, 0);
}

TEST_F(NewHorizonsCartStores, InvalidStoresPacketsAreRejectedBeforeChangingTheCart)
{
	ASSERT_NO_FATAL_FAILURE(start());
	ASSERT_NO_FATAL_FAILURE(equip(first, "new-horizons:royalSupplyWagon"));
	const auto * cart = newHorizonsCartStores::equippedCart(first);
	SetCartStores tooMany;
	tooMany.hero = first->id;
	tooMany.artifact = cart->getId();
	tooMany.stores = 4;
	EXPECT_THROW(gameState()->apply(tooMany), std::runtime_error);
	SetCartStores foreign = tooMany;
	foreign.stores = 1;
	foreign.hero = second->id;
	EXPECT_THROW(gameState()->apply(foreign), std::runtime_error);
	EXPECT_EQ(cart->getSavedCartStores(), CArtifactInstance::FULL_CART_STORES);

	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT;
	EXPECT_THROW(older.oser & tooMany, std::runtime_error);
}

TEST_F(NewHorizonsCartStores, CurrentSavesKeepStoresAndOlderSavesLoadFull)
{
	ASSERT_NO_FATAL_FAILURE(start());
	ASSERT_NO_FATAL_FAILURE(equip(first, "new-horizons:royalSupplyWagon"));
	auto * cart = const_cast<CArtifactInstance *>(newHorizonsCartStores::equippedCart(first));
	cart->setSavedCartStores(1);

	auto current = writeCart(*cart, ESerializationVersion::CURRENT);
	CArtifactInstance restored(gameState().get());
	CMemorySerializer reader(current);
	reader.iser.version = ESerializationVersion::CURRENT;
	reader.iser & restored;
	EXPECT_EQ(restored.getSavedCartStores(), 1);
	EXPECT_EQ(restored.getTypeId(), cart->getTypeId());

	// An older writer refuses to drop spent Stores; a full Cart writes the older layout.
	EXPECT_THROW(writeCart(*cart, ESerializationVersion::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT), std::runtime_error);
	cart->setSavedCartStores(CArtifactInstance::FULL_CART_STORES);
	auto older = writeCart(*cart, ESerializationVersion::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT);
	EXPECT_LT(older.size(), current.size());
	CArtifactInstance loaded(gameState().get());
	loaded.setSavedCartStores(2);
	CMemorySerializer olderReader(older);
	olderReader.iser.version = ESerializationVersion::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT;
	olderReader.iser & loaded;
	EXPECT_EQ(loaded.getSavedCartStores(), CArtifactInstance::FULL_CART_STORES);

	EXPECT_THROW(cart->setSavedCartStores(newHorizonsCartStores::MAX_SAVED_STORES + 1), std::runtime_error);
	EXPECT_THROW(cart->setSavedCartStores(-2), std::runtime_error);
}

namespace
{
/// Strict progression fills lower tiers first, so an Advanced perk follows Swift Orderlies (Tent only).
void grantQuartermasterPerk(CGHeroInstance * hero, const char * perk, MasteryLevel::Type rank)
{
	const SecondarySkill quartermaster(SecondarySkill::decode("new-horizons:quartermaster"));
	hero->setSecSkillLevel(quartermaster, rank, ChangeValueMode::ABSOLUTE);
	if(rank >= MasteryLevel::ADVANCED)
		hero->applyPerkSelection({"new-horizons:quartermaster", "new-horizons:quartermaster.swiftOrderlies"});
	hero->applyPerkSelection({"new-horizons:quartermaster", perk});
}
}

// Quartermaster Well-Stocked: a fourth Store; a new Cart comes full and a transfer caps at the holder's capacity.
TEST_F(NewHorizonsCartStores, WellStockedHoldsAFourthStore)
{
	ASSERT_NO_FATAL_FAILURE(start());
	ASSERT_NO_FATAL_FAILURE(grantQuartermasterPerk(first, "new-horizons:quartermaster.wellStocked", MasteryLevel::BASIC));
	ASSERT_NO_FATAL_FAILURE(equip(first, "new-horizons:royalSupplyWagon"));
	EXPECT_EQ(newHorizonsCartStores::maxCartStores(first), 4);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 4);
	EXPECT_EQ(newHorizonsCartStores::maxCartStores(second), 3);
	cartStoresTransactions::consumeAfterBattle(*handler, first, nullptr);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 3);
	setStores(first, 4);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 4);
	handler->heroExchange(first->id, second->id);
	ASSERT_TRUE(handler->moveArtifact(CART_PLAYER, ArtifactLocation(first->id, ArtifactPosition::MACH2),
		ArtifactLocation(second->id, ArtifactPosition::MACH2)));
	EXPECT_EQ(newHorizonsCartStores::cartStores(second), 3);
}

// Quartermaster Forager: half-price Stores, and a won battle refills an emptied Cart with one Store.
TEST_F(NewHorizonsCartStores, ForagerHalvesTheRefillAndRestoresAStoreAfterAWin)
{
	ASSERT_NO_FATAL_FAILURE(start());
	ASSERT_NO_FATAL_FAILURE(grantQuartermasterPerk(first, "new-horizons:quartermaster.forager", MasteryLevel::ADVANCED));
	ASSERT_NO_FATAL_FAILURE(equip(first, "new-horizons:musterDrum"));
	ASSERT_NO_FATAL_FAILURE(equip(second, "new-horizons:musterDrum"));
	EXPECT_EQ(newHorizonsCartStores::refillGoldPerStore(first), 150);
	EXPECT_EQ(newHorizonsCartStores::refillGoldPerStore(second), 300);
	const auto quote = [this]() { return newHorizonsCartStores::refillQuote(first, 10000); };
	setStores(first, 1);
	EXPECT_EQ(quote().stores, 2);
	EXPECT_EQ(quote().gold, 300);
	// A won battle that spends the last Store leaves one; a lost battle or a stocked Cart do not.
	cartStoresTransactions::consumeAfterBattle(*handler, first, second, first);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 1);
	cartStoresTransactions::consumeAfterBattle(*handler, first, second, second);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 0);
	setStores(second, 1);
	cartStoresTransactions::consumeAfterBattle(*handler, first, second, second);
	EXPECT_EQ(newHorizonsCartStores::cartStores(second), 0);
	cartStoresTransactions::consumeAfterBattle(*handler, first, nullptr, first);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 1);
	setStores(first, 3);
	cartStoresTransactions::consumeAfterBattle(*handler, first, nullptr, first);
	EXPECT_EQ(newHorizonsCartStores::cartStores(first), 2);
}
