/*
 * NewHorizonsMovementArtifactTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"

#include "../battles/FullGameSnapshotTypes.h"
#include "../../mock/GameHandlerTestServer.h"
#include "../../mock/TinyH3MBuilder.h"
#include "../../mock/TinyMapGameTest.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/entities/artifact/ArtifactUtils.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/ArtifactLocation.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/CGameHandler.h"

namespace
{
const PlayerColor PLAYER(0);

/// Taking off an item takes away the Movement it gave this morning, and nothing else.
class NewHorizonsMovementArtifactTest : public TinyMapGameTest
{
protected:
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;
	CGHeroInstance * hero = nullptr;
	CGHeroInstance * other = nullptr;
	/// Daily Movement without any item.
	int own = 0;

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).name("MovementArtifact")
			.playerActive(PLAYER)
			.playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(0), PLAYER)
			.hero({6, 5, 0}, HeroTypeID(1), PLAYER)
			.hero({20, 20, 0}, HeroTypeID(2), PlayerColor(1));
		startWithMap(std::move(builder));
		server = std::make_unique<GameHandlerTestServer>(gameState(), PLAYER);
		handler = std::make_unique<CGameHandler>(*server, gameState());
		hero = findHeroAt({5, 5, 0});
		other = findHeroAt({6, 5, 0});
		ASSERT_TRUE(hero && other);
		ASSERT_TRUE(hero->usesNewHorizonsMovement());
		own = hero->movementPointsLimit();
		ASSERT_GT(own, 100);
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	static ArtifactID artifact(const char * key)
	{
		return ArtifactID(ArtifactID::decode(key));
	}

	void give(CGHeroInstance * target, const char * key, ArtifactPosition slot)
	{
		ASSERT_TRUE(handler->giveHeroNewArtifact(target, artifact(key), slot));
	}

	void move(const CGHeroInstance * from, ArtifactPosition source, const CGHeroInstance * to, ArtifactPosition destination)
	{
		BulkMoveArtifacts pack(PLAYER, from->id, to->id, false);
		if(to->getArt(destination) && ArtifactUtils::isSlotEquipment(destination))
			pack.artsPack1.emplace_back(destination, source);
		pack.artsPack0.emplace_back(source, destination);
		handler->sendAndApply(pack);
	}

	void takeOff(ArtifactPosition slot)
	{
		move(hero, slot, hero, ArtifactPosition::BACKPACK_START);
	}

	void spend(int points)
	{
		handler->setMovePoints(hero->id, hero->movementPointsRemaining() - points);
	}
};
}

TEST_F(NewHorizonsMovementArtifactTest, TakingBootsOffRemovesTheirMovementAndPuttingThemBackRestoresNothing)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	ASSERT_EQ(hero->movementPointsRemaining(), own + 60);
	spend(20);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own - 20);
	move(hero, ArtifactPosition::BACKPACK_START, hero, ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own - 20);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own - 20) << "The same Movement is not taken twice";
	move(hero, ArtifactPosition::BACKPACK_START, hero, ArtifactPosition::FEET);
	handler->onNewTurn();
	EXPECT_EQ(hero->movementPointsRemaining(), own + 60) << "The next morning brings it back";
}

TEST_F(NewHorizonsMovementArtifactTest, MovementNeverFallsBelowZero)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	spend(own + 60 - 25);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), 0);
}

TEST_F(NewHorizonsMovementArtifactTest, BootsPutOnDuringTheDayCostNothingWhenTheyComeOff)
{
	handler->onNewTurn();
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
}

TEST_F(NewHorizonsMovementArtifactTest, OnlyTheItemWornSinceMorningCosts)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	give(hero, "core:equestriansGloves", ArtifactPosition::RIGHT_RING);
	takeOff(ArtifactPosition::RIGHT_RING);
	EXPECT_EQ(hero->movementPointsRemaining(), own + 60);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
}

TEST_F(NewHorizonsMovementArtifactTest, BootsGivenToAnotherHeroHelpThemOnlyFromTheNextMorning)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	const int before = other->movementPointsRemaining();
	move(hero, ArtifactPosition::FEET, other, ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
	EXPECT_EQ(other->movementPointsRemaining(), before);
	handler->onNewTurn();
	EXPECT_EQ(hero->movementPointsRemaining(), own);
	EXPECT_EQ(other->movementPointsRemaining(), before + 60);
}

TEST_F(NewHorizonsMovementArtifactTest, ADirectSwapOfEqualBootsCostsNothing)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	give(other, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	const int before = other->movementPointsRemaining();
	move(hero, ArtifactPosition::FEET, other, ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own + 60);
	EXPECT_EQ(other->movementPointsRemaining(), before);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
}

TEST_F(NewHorizonsMovementArtifactTest, ASaveInTheMiddleOfTheDayKeepsTheRule)
{
	handler->onNewTurn();
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	const auto saved = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(saved);
	BulkEraseArtifacts erase;
	erase.artHolder = hero->id;
	erase.posPack.push_back(ArtifactPosition::FEET);
	restored.apply(erase);
	EXPECT_EQ(restored.getHero(hero->id)->movementPointsRemaining(), own);
}

TEST_F(NewHorizonsMovementArtifactTest, AnOlderSaveCountsWornItemsSinceMorningAndTakesTheirNewValues)
{
	handler->onNewTurn();
	const int attack = hero->getPrimSkillLevel(PrimarySkill::ATTACK);
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	give(hero, "core:quietEyeOfTheDragon", ArtifactPosition::RIGHT_RING);
	// The value that the ring had when the older save was written.
	for(const auto & bonus : hero->getArt(ArtifactPosition::RIGHT_RING)->getExportedBonusList())
		bonus->val = 1;

	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_PENDING_HERO_CHOICES;
	older.oser & *gameState();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadReplaySnapshot({older.extractBuffer(), ESerializationVersion::NEW_HORIZONS_PENDING_HERO_CHOICES});
	const auto * loaded = restored.getHero(hero->id);
	EXPECT_EQ(loaded->getPrimSkillLevel(PrimarySkill::ATTACK), attack + 5);
	EXPECT_EQ(newHorizonsItemMovement::movementCostOfRemoval(*loaded, ArtifactPosition::FEET), 60);
	BulkEraseArtifacts erase;
	erase.artHolder = hero->id;
	erase.posPack.push_back(ArtifactPosition::FEET);
	restored.apply(erase);
	EXPECT_EQ(loaded->movementPointsRemaining(), own - 60);
}

TEST_F(NewHorizonsMovementArtifactTest, TheCostOfRemovalIsKnownBeforehand)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	give(hero, "core:crownOfTheSupremeMagi", ArtifactPosition::HEAD);
	handler->onNewTurn();
	hero->setNormalSpellPoints(hero->manaLimit());
	EXPECT_EQ(newHorizonsItemMovement::movementCostOfRemoval(*hero, ArtifactPosition::FEET), 60);
	EXPECT_EQ(newHorizonsItemMovement::manaCostOfRemoval(*hero, ArtifactPosition::FEET), 0);
	EXPECT_EQ(newHorizonsItemMovement::movementCostOfRemoval(*hero, ArtifactPosition::HEAD), 0);
	const int promised = newHorizonsItemMovement::manaCostOfRemoval(*hero, ArtifactPosition::HEAD);
	EXPECT_GT(promised, 0);
	const int before = hero->getNormalSpellPoints();
	takeOff(ArtifactPosition::HEAD);
	EXPECT_EQ(hero->getNormalSpellPoints(), before - promised);
	spend(own + 60 - 25);
	EXPECT_EQ(newHorizonsItemMovement::movementCostOfRemoval(*hero, ArtifactPosition::FEET), 25);
}

TEST_F(NewHorizonsMovementArtifactTest, QuietEyeOfTheDragonFollowsTheNewScaleAndAddsUp)
{
	const int attack = hero->getPrimSkillLevel(PrimarySkill::ATTACK);
	const int defense = hero->getPrimSkillLevel(PrimarySkill::DEFENSE);
	give(hero, "core:quietEyeOfTheDragon", ArtifactPosition::RIGHT_RING);
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::ATTACK), attack + 5);
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::DEFENSE), defense + 5);
	give(hero, "core:quietEyeOfTheDragon", ArtifactPosition::LEFT_RING);
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::ATTACK), attack + 10);
	EXPECT_EQ(hero->getPrimSkillLevel(PrimarySkill::DEFENSE), defense + 10);
}
