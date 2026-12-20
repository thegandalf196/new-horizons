/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../server/battles/FullGameSnapshotTypes.h"
#include "../../lib/entities/hero/NewHorizonsHoardedPower.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"

using namespace newHorizonsHeroes;

namespace
{
class DailyManaServer final : public GameHandlerTestServer
{
public:
	using GameHandlerTestServer::GameHandlerTestServer;
	std::optional<NewTurn> lastTurn;
	void applyPack(CPackForClient & pack) override
	{
		if(auto * turn = dynamic_cast<NewTurn *>(&pack))
			lastTurn = *turn;
		GameHandlerTestServer::applyPack(pack);
	}
};
}

class HoardedPowerDaily : public TinyMapGameTest
{
protected:
	bool historical = false;
	Services * gameServices() override { return LIBRARY; }
	void configurePlayer(PlayerSettings & settings) const override { settings.bonus = PlayerStartingBonus::GOLD; }
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		if(historical)
			heroes["revisedSpecialties"].Struct().erase("hoardedPower");
		heroes.setOverrideFlag(true); // Captured absence replaces the installed row.
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroes);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
	void start(bool nagashOwned = true)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode(nagashOwned ? "core:nagash" : "core:christian")), PlayerColor(0))
			.town({18, 18, 0}, FactionID::NECROPOLIS, PlayerColor(0));
		startWithMap(std::move(builder));
	}
	void prepare(CGHeroInstance * hero, int normal = 100, int buffer = 0)
	{
		hero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		// Pin the ordinary fixed amount without depending on future starting perks.
		auto recovery = std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::MANA_REGENERATION, BonusSource::OTHER, 5, BonusSourceID());
		recovery->valType = BonusValueType::INDEPENDENT_MAX;
		hero->addNewBonus(recovery);
		ASSERT_EQ(hero->manaLimit(), 100);
		ASSERT_EQ(hero->manaRegain(), 5);
		hero->initializeSpellPoints(normal, buffer);
	}
	void guild(CGHeroInstance * hero, bool built = true)
	{
		auto * town = findAll<CGTownInstance>().front();
		if(built)
			town->addBuilding(BuildingID::MAGES_GUILD_1);
		else
			town->removeBuilding(BuildingID::MAGES_GUILD_1);
		hero->setVisitedTown(town, false);
	}
	void turn(unsigned day)
	{
		NewTurn pack;
		pack.day = day;
		gameState()->apply(pack);
	}
	void pools(const CGHeroInstance * hero, int normal, int buffer)
	{
		EXPECT_EQ(hero->getNormalSpellPoints(), normal);
		EXPECT_EQ(hero->getBufferSpellPoints(), buffer);
		EXPECT_EQ(hero->getManaAvailable(), int64_t{normal} + buffer);
	}
};

TEST_F(HoardedPowerDaily, RealServerOpeningDayEarnsNoBufferThenNextDayDoes)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero));
	DailyManaServer server(gameState());
	CGameHandler handler(server, gameState());
	handler.onNewTurn();
	ASSERT_TRUE(server.lastTurn);
	ASSERT_EQ(server.lastTurn->day, 1u);
	pools(hero, 100, 0);
	EXPECT_TRUE(server.lastTurn->heroesMana.empty());
	handler.onNewTurn();
	ASSERT_EQ(server.lastTurn->day, 2u);
	pools(hero, 100, 5);
	EXPECT_TRUE(server.lastTurn->heroesMana.empty());
}

TEST_F(HoardedPowerDaily, GuildRefillIsSeparateFromFixedRecoveryAcrossNormalDeficits)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero));
	guild(hero);
	hero->initializeSpellPoints(98, 0);
	turn(1);
	pools(hero, 100, 0);
	unsigned day = 2;
	for(const auto & [normal, expectedBuffer] : std::vector<std::pair<int, int>>{{0, 0}, {90, 0}, {98, 3}, {100, 5}})
	{
		SCOPED_TRACE(normal);
		hero->initializeSpellPoints(normal, 0);
		turn(day++);
		pools(hero, 100, expectedBuffer);
	}
}

TEST_F(HoardedPowerDaily, FieldAndTownWithoutGuildFillNormalBeforeBufferAndRespectHeadroom)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero, 98));
	turn(2);
	pools(hero, 100, 3);
	guild(hero, false);
	hero->initializeSpellPoints(90, 0);
	turn(3);
	pools(hero, 95, 0);
	hero->initializeSpellPoints(100, 9);
	turn(4);
	pools(hero, 100, 10);
	turn(5);
	pools(hero, 100, 10);
}

TEST_F(HoardedPowerDaily, OldPrequotedNormalAndDuplicateBufferRowsAreRecomputedOnce)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero, 98));
	NewTurn old;
	old.day = 2;
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::GRANT_BUFFER, 5);
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::SET_NORMAL, 100);
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::GRANT_BUFFER, 5);
	gameState()->apply(old);
	pools(hero, 100, 3);
}

TEST_F(HoardedPowerDaily, ExpiredCapacityIsDiscardedBeforeRecoveryAndCannotReturn)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero));
	auto capacity = std::make_shared<Bonus>(BonusDuration::ONE_DAY, BonusType::PRIMARY_SKILL,
		BonusSource::OTHER, 100, BonusSourceID(), BonusSubtypeID(PrimarySkill::KNOWLEDGE));
	hero->addNewBonus(capacity);
	ASSERT_EQ(hero->manaLimit(), 200);
	hero->initializeSpellPoints(200, 0);
	turn(2);
	pools(hero, 100, 5); // Lost Normal is not recovered as Buffer.
	hero->addNewBonus(capacity);
	hero->initializeSpellPoints(200, 20);
	turn(3);
	pools(hero, 100, 10); // Existing Buffer is trimmed before headroom is quoted.
	capacity->duration = BonusDuration::PERMANENT;
	hero->addNewBonus(capacity);
	ASSERT_EQ(hero->manaLimit(), 200);
	pools(hero, 100, 10);
}

TEST_F(HoardedPowerDaily, ExpiredRecoveryIsNotGrantedEvenWhenOldPacketQuotedIt)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero));
	auto recovery = std::make_shared<Bonus>(BonusDuration::N_DAYS, BonusType::MANA_REGENERATION,
		BonusSource::OTHER, 50, BonusSourceID());
	recovery->turnsRemain = 1;
	hero->addNewBonus(recovery);
	ASSERT_GT(hero->manaRegain(), 5);
	NewTurn old;
	old.day = 2;
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::GRANT_BUFFER, 10);
	gameState()->apply(old);
	pools(hero, 100, 5);
}

TEST_F(HoardedPowerDaily, HistoricalNagashKeepsAuthoredManaAndNeverGetsImplicitBuffer)
{
	historical = true;
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero, 90));
	ASSERT_FALSE(hoardedPowerCap(*hero));
	NewTurn old;
	old.day = 2;
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::SET_NORMAL, 93);
	gameState()->apply(old);
	pools(hero, 93, 0);
}

TEST_F(HoardedPowerDaily, OtherHeroKeepsAuthoredManaAndDoesNotReceiveImplicitRecovery)
{
	ASSERT_NO_FATAL_FAILURE(start(false));
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero, 90));
	NewTurn old;
	old.day = 2;
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::SET_NORMAL, 93);
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::GRANT_BUFFER, 17);
	gameState()->apply(old);
	pools(hero, 93, 17);
}

TEST_F(HoardedPowerDaily, PoolOnlyRecoversListedHeroAndOpeningDayEarnsNoBuffer)
{
	ASSERT_NO_FATAL_FAILURE(start(false));
	const auto id = HeroTypeID(HeroTypeID::decode("core:nagash"));
	auto * hero = gameState()->getMap().tryGetFromHeroPool(id);
	ASSERT_NE(hero, nullptr);
	ASSERT_NO_FATAL_FAILURE(prepare(hero));
	ASSERT_TRUE(gameState()->heroesPool->unusedHeroesFromPool().contains(id));
	gameState()->heroesPool->onNewDay(true);
	pools(hero, 100, 0);
	CSimpleArmy noArmy;
	gameState()->heroesPool->setHeroForPlayer(PlayerColor(0), TavernHeroSlot::RANDOM,
		id, noArmy, TavernSlotRole::SINGLE_UNIT, false);
	gameState()->heroesPool->onNewDay(false);
	pools(hero, 100, 0);
	gameState()->heroesPool->onNewDay(true);
	pools(hero, 100, 5);
	auto hired = gameState()->heroesPool->takeHeroFromPool(id);
	ASSERT_NE(hired, nullptr);
	pools(hired.get(), 100, 5);
}

TEST_F(HoardedPowerDaily, RepeatedOwnedRosterReferenceStillEarnsOnlyOneRecovery)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero));
	gameState()->players.at(PlayerColor(0)).addOwnedObject(hero);
	turn(2);
	pools(hero, 100, 5);
}

TEST_F(HoardedPowerDaily, LevelOneTwentyFiveManaStartsWithoutBufferThenCapsAtTwo)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	hero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 25, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(hero->level, 1);
	ASSERT_EQ(hero->manaLimit(), 25);
	ASSERT_EQ(hoardedPowerCap(*hero), 2);
	auto recovery = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MANA_REGENERATION,
		BonusSource::OTHER, 1, BonusSourceID());
	recovery->valType = BonusValueType::INDEPENDENT_MIN;
	hero->addNewBonus(recovery);
	ASSERT_EQ(hero->manaRegain(), 1);
	hero->initializeSpellPoints(25, 0);
	turn(1);
	pools(hero, 25, 0);
	turn(2);
	pools(hero, 25, 1);
	turn(3);
	pools(hero, 25, 2);
	turn(4);
	pools(hero, 25, 2);
}

TEST_F(HoardedPowerDaily, UnownedNagashDoesNotRecoverFromAnOldQuotedPacket)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero, 98));
	SetObjectProperty owner;
	owner.id = hero->id;
	owner.what = ObjProperty::OWNER;
	owner.identifier = PlayerColor::NEUTRAL;
	gameState()->apply(owner);
	ASSERT_EQ(hero->getOwner(), PlayerColor::NEUTRAL);
	NewTurn old;
	old.day = 2;
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::SET_NORMAL, 100);
	old.heroesMana.emplace_back(hero->id, SetMana::Operation::GRANT_BUFFER, 5);
	gameState()->apply(old);
	pools(hero, 98, 0);
}

TEST_F(HoardedPowerDaily, UnlistedPoolDiscardsExpiredCapacityWithoutGrantingDailyRecovery)
{
	ASSERT_NO_FATAL_FAILURE(start(false));
	const auto id = HeroTypeID(HeroTypeID::decode("core:nagash"));
	auto * hero = gameState()->getMap().tryGetFromHeroPool(id);
	ASSERT_NE(hero, nullptr);
	ASSERT_NO_FATAL_FAILURE(prepare(hero));
	auto capacity = std::make_shared<Bonus>(BonusDuration::N_DAYS, BonusType::PRIMARY_SKILL,
		BonusSource::OTHER, 100, BonusSourceID(), BonusSubtypeID(PrimarySkill::KNOWLEDGE));
	capacity->turnsRemain = 1;
	hero->addNewBonus(capacity);
	ASSERT_EQ(hero->manaLimit(), 200);
	hero->initializeSpellPoints(200, 20);
	gameState()->heroesPool->onNewDay(true);
	pools(hero, 100, 10);
	CSimpleArmy noArmy;
	gameState()->heroesPool->setHeroForPlayer(PlayerColor(0), TavernHeroSlot::RANDOM,
		id, noArmy, TavernSlotRole::SINGLE_UNIT, false);
	hero->initializeSpellPoints(98, 0);
	gameState()->heroesPool->onNewDay(true);
	pools(hero, 100, 3);
}

TEST_F(HoardedPowerDaily, SaveAndRepeatedLoadPreserveDayAndPoolsWithoutExtraRecovery)
{
	ASSERT_NO_FATAL_FAILURE(start());
	auto * hero = findHeroAt({5, 5, 0});
	ASSERT_NO_FATAL_FAILURE(prepare(hero, 98));
	const auto before = gameState()->saveToMemory();
	turn(2);
	pools(hero, 100, 3);
	const auto after = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(before);
	pools(restored.getHero(hero->id), 98, 0);
	EXPECT_EQ(restored.day, 0u);
	for(int load = 0; load < 2; ++load)
	{
		restored.loadFromMemory(after);
		pools(restored.getHero(hero->id), 100, 3);
		EXPECT_EQ(restored.day, 2u);
	}
	auto * decoded = restored.getHero(hero->id);
	ASSERT_TRUE(decoded->spendSpellPoints(4));
	pools(decoded, 99, 0); // Buffer is spent first.
}
