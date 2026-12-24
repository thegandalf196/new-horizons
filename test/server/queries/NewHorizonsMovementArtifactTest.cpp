/*
 * NewHorizonsMovementArtifactTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"

#include "../battles/FullGameSnapshotTypes.h"
#include "../../OriginalDataRequirement.h"
#include "../../mock/GameHandlerTestServer.h"
#include "../../mock/TinyH3MBuilder.h"
#include "../../mock/TinyMapGameTest.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/entities/artifact/ArtifactUtils.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/gameState/TavernSlot.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapObjects/CRewardableObject.h"
#include "../../../lib/mapObjects/TravelItems.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/ArtifactLocation.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../lib/pathfinder/NewHorizonsMarchLeft.h"
#include "../../../lib/pathfinder/TurnInfo.h"
#include "../../../lib/rewardable/Reward.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/serializer/JsonDeserializer.h"
#include "../../../lib/serializer/JsonSerializer.h"
#include "../../../server/CGameHandler.h"

namespace
{
const PlayerColor PLAYER(0);

class RefillObject : public CRewardableObject
{
public:
	using CRewardableObject::CRewardableObject;
	using Rewardable::Interface::grantRewardAfterLevelup;
	using Rewardable::Interface::grantRewardBeforeLevelup;
};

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
		// A random starting bonus may be an artifact, in a slot that a test needs.
		for(const auto * bare : {hero, other})
			undress(*bare);
		own = hero->movementPointsLimit();
		ASSERT_GT(own, 100);
	}

	void undress(const CGHeroInstance & target)
	{
		BulkEraseArtifacts erase;
		erase.artHolder = target.id;
		for(const auto & [slot, info] : target.artifactsWorn)
			if(!info.locked && slot != ArtifactPosition::SPELLBOOK && slot != ArtifactPosition::MACH4)
				erase.posPack.push_back(slot);
		if(!erase.posPack.empty())
			handler->sendAndApply(erase);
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

	static int share(int amount, int kept, int limit)
	{
		return amount * std::min(kept, limit) / limit;
	}

	/// A boat beside the hero, who boards it with the Movement that boarding leaves.
	void board(bool free = true)
	{
		const int3 harbour(5, 6, 0);
		if(free)
			hero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::FREE_SHIP_BOARDING,
				BonusSource::OTHER, 1, BonusSourceID()));
		map()->getTile(harbour).terrainType = ETerrainId::WATER;
		handler->createBoat(harbour, BoatId::CASTLE, PLAYER);
		cross(TryMoveHero::EMBARK, harbour);
		ASSERT_TRUE(hero->inBoat());
	}

	void land()
	{
		cross(TryMoveHero::DISEMBARK, {5, 5, 0});
		ASSERT_FALSE(hero->inBoat());
	}

	/// The step itself costs nothing here, so that the numbers show only the change of the limit.
	void cross(TryMoveHero::EResult result, const int3 & destination)
	{
		TryMoveHero pack;
		pack.id = hero->id;
		pack.result = result;
		pack.start = hero->anchorPos();
		pack.end = hero->convertFromVisitablePos(destination);
		const auto info = hero->getTurnInfo(0);
		pack.movePoints = hero->movementPointsAfterEmbark(hero->movementPointsRemaining(), 0,
			result == TryMoveHero::DISEMBARK, info.get());
		handler->sendAndApply(pack);
	}

	/// Dismisses the hero and hires them again on the same day.
	void rehire(const int3 & position)
	{
		const auto type = hero->getHeroTypeID();
		ASSERT_TRUE(handler->removeObject(hero, PLAYER));
		SetAvailableHero offer;
		offer.player = PLAYER;
		offer.slotID = TavernHeroSlot::NATIVE;
		offer.roleID = TavernSlotRole::SINGLE_UNIT;
		offer.hid = type;
		offer.army.setCreature(SlotID(0), CreatureID(0), 1);
		offer.replenishPoints = true;
		handler->sendAndApply(offer);
		HeroRecruited recruit;
		recruit.hid = type;
		recruit.player = PLAYER;
		recruit.tile = position;
		handler->sendAndApply(recruit);
		hero = findHeroAt(position);
		ASSERT_NE(hero, nullptr);
	}

	void reward(int percentage, int points, int overflowFactor)
	{
		RefillObject object(hero->cb);
		object.id = ObjectInstanceID(0);
		Rewardable::VisitInfo info;
		info.reward.movePercentage = percentage;
		info.reward.movePoints = points;
		info.reward.moveOverflowFactor = overflowFactor;
		object.grantRewardAfterLevelup(*handler, info, hero, hero);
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
	EXPECT_EQ(newHorizonsItemDay::movementCostOfRemoval(*loaded, ArtifactPosition::FEET), 60);
	BulkEraseArtifacts erase;
	erase.artHolder = hero->id;
	erase.posPack.push_back(ArtifactPosition::FEET);
	restored.apply(erase);
	EXPECT_EQ(loaded->movementPointsRemaining(), own - 60);
}

TEST_F(NewHorizonsMovementArtifactTest, TheHatPutOnBeforeBoardingCostsItsShareAtSea)
{
	handler->onNewTurn();
	ASSERT_EQ(hero->movementPointsRemaining(), own);
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	ASSERT_NO_FATAL_FAILURE(board());
	ASSERT_EQ(hero->movementPointsRemaining(), own + 150);
	EXPECT_EQ(newHorizonsItemDay::movementCostOfRemoval(*hero, ArtifactPosition::HEAD), 150);
	const int before = other->movementPointsRemaining();
	move(hero, ArtifactPosition::HEAD, other, ArtifactPosition::HEAD);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
	EXPECT_EQ(other->movementPointsRemaining(), before);
}

TEST_F(NewHorizonsMovementArtifactTest, TheHatCostsOnlyItsShareOfTheMovementKeptOnBoarding)
{
	handler->onNewTurn();
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	spend(own / 2);
	ASSERT_NO_FATAL_FAILURE(board());
	const int kept = hero->movementPointsRemaining();
	ASSERT_EQ(kept, (own + 150) / 2);
	takeOff(ArtifactPosition::HEAD);
	EXPECT_EQ(hero->movementPointsRemaining(), kept - share(150, kept, own + 150));
	EXPECT_EQ(hero->movementPointsRemaining(), own / 2);
}

TEST_F(NewHorizonsMovementArtifactTest, TheHatCostsNothingAfterLanding)
{
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	ASSERT_NO_FATAL_FAILURE(board());
	handler->onNewTurn();
	ASSERT_EQ(hero->movementPointsRemaining(), own + 150);
	ASSERT_NO_FATAL_FAILURE(land());
	ASSERT_EQ(hero->movementPointsRemaining(), own);
	EXPECT_EQ(newHorizonsItemDay::movementCostOfRemoval(*hero, ArtifactPosition::HEAD), 0);
	takeOff(ArtifactPosition::HEAD);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
}

TEST_F(NewHorizonsMovementArtifactTest, BootsCostTheSameBeforeAndAfterBoarding)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	ASSERT_EQ(hero->movementPointsRemaining(), own + 60);
	ASSERT_NO_FATAL_FAILURE(board());
	ASSERT_EQ(hero->movementPointsRemaining(), own);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own) << "Boarding already left the boots' Movement ashore";
}

TEST_F(NewHorizonsMovementArtifactTest, BootsTakenOffBeforeBoardingLeaveTheSameMovement)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	takeOff(ArtifactPosition::FEET);
	ASSERT_NO_FATAL_FAILURE(board());
	EXPECT_EQ(hero->movementPointsRemaining(), own);
}

TEST_F(NewHorizonsMovementArtifactTest, BootsPutOnAtSeaCostTheirShareAfterLanding)
{
	ASSERT_NO_FATAL_FAILURE(board());
	handler->onNewTurn();
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	ASSERT_NO_FATAL_FAILURE(land());
	ASSERT_EQ(hero->movementPointsRemaining(), own + 60);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
}

TEST_F(NewHorizonsMovementArtifactTest, BoardingThatLeavesNothingLeavesNothingToTake)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	give(hero, "core:necklaceOfOceanGuidance", ArtifactPosition::NECK);
	handler->onNewTurn();
	ASSERT_NO_FATAL_FAILURE(board(false));
	ASSERT_EQ(hero->movementPointsRemaining(), 0);
	// Movement of another origin arrives afterwards and is not the items' to take.
	handler->setMovePoints(hero->id, 100);
	takeOff(ArtifactPosition::FEET);
	takeOff(ArtifactPosition::NECK);
	EXPECT_EQ(hero->movementPointsRemaining(), 100);
}

TEST_F(NewHorizonsMovementArtifactTest, ARefillFromAMapObjectCountsWhatIsWornThen)
{
	handler->onNewTurn();
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	spend(own);
	reward(100, 0, 100);
	ASSERT_EQ(hero->movementPointsRemaining(), own + 60);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own) << "The full refill included the boots";
}

TEST_F(NewHorizonsMovementArtifactTest, ARefillUpToTheDailyLimitCountsTheShareOfTheBoots)
{
	handler->onNewTurn();
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	spend(own - 10);
	reward(-1, 40, 0);
	ASSERT_EQ(hero->movementPointsRemaining(), 50);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), 50 - share(60, 50, own + 60));
}

TEST_F(NewHorizonsMovementArtifactTest, AFixedGiftOfMovementIsNotTheItemsToTake)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	spend(own + 60 - 10);
	reward(-1, 40, 100);
	ASSERT_EQ(hero->movementPointsRemaining(), 50);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), 40) << "Only 10 of the morning's Movement were left";
}

TEST_F(NewHorizonsMovementArtifactTest, AHeroRefilledInTheTavernBringsTheMovementOfTheItemsWorn)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	ASSERT_NO_FATAL_FAILURE(board());
	handler->onNewTurn();
	ASSERT_EQ(hero->movementPointsRemaining(), own + 150);
	rehire({5, 5, 0});
	ASSERT_EQ(hero->movementPointsRemaining(), own + 60) << "The tavern refills them for the land";
	takeOff(ArtifactPosition::HEAD);
	EXPECT_EQ(hero->movementPointsRemaining(), own + 60);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
}

TEST_F(NewHorizonsMovementArtifactTest, AHeroWhoKeepsTheSpentDayInTheTavernKeepsTheRecord)
{
	handler->onNewTurn();
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	spend(own / 2);
	rehire({5, 5, 0});
	ASSERT_EQ(hero->movementPointsRemaining(), own - own / 2);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own - own / 2) << "The boots gave nothing today";
}

TEST_F(NewHorizonsMovementArtifactTest, ASightItemCountsFromTheNextDawn)
{
	handler->onNewTurn();
	const int sight = hero->getSightRadius();
	give(hero, "core:spyglass", ArtifactPosition::MISC1);
	EXPECT_EQ(hero->getSightRadius(), sight);
	handler->onNewTurn();
	EXPECT_EQ(hero->getSightRadius(), sight + 1);
	takeOff(ArtifactPosition::MISC1);
	EXPECT_EQ(hero->getSightRadius(), sight);
	move(hero, ArtifactPosition::BACKPACK_START, hero, ArtifactPosition::MISC1);
	EXPECT_EQ(hero->getSightRadius(), sight + 1) << "It was worn at dawn and is worn now";
}

TEST_F(NewHorizonsMovementArtifactTest, TheSightWatchFollowsASightItemAtDawn)
{
	auto & watch = gameState()->sightWatch;
	watch.start(*gameState(), SightWatch::Stage::COUNT);
	const auto exact = [&](const char * when) { EXPECT_EQ(watch.rebuild(*gameState()), 0) << when; };
	handler->onNewTurn();
	exact("first dawn");
	const int sight = hero->getSightRadius();
	give(hero, "core:spyglass", ArtifactPosition::MISC1);
	exact("put on");
	handler->onNewTurn();
	ASSERT_EQ(hero->getSightRadius(), sight + 1);
	exact("the item counts");
	takeOff(ArtifactPosition::MISC1);
	exact("taken off");
	move(hero, ArtifactPosition::BACKPACK_START, hero, ArtifactPosition::MISC1);
	exact("put on again");
}

TEST_F(NewHorizonsMovementArtifactTest, ASightItemPassedOnServesOneHeroADay)
{
	give(hero, "core:spyglass", ArtifactPosition::MISC1);
	handler->onNewTurn();
	const int sight = other->getSightRadius();
	move(hero, ArtifactPosition::MISC1, other, ArtifactPosition::MISC1);
	EXPECT_EQ(other->getSightRadius(), sight);
	handler->onNewTurn();
	EXPECT_EQ(other->getSightRadius(), sight + 1);
}

TEST_F(NewHorizonsMovementArtifactTest, ASaveInTheMiddleOfTheDayKeepsTheDawnOfSightItems)
{
	handler->onNewTurn();
	const int sight = hero->getSightRadius();
	give(hero, "core:spyglass", ArtifactPosition::MISC1);
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored.getHero(hero->id)->getSightRadius(), sight);
}

TEST_F(NewHorizonsMovementArtifactTest, BoardingAndADayInTheTavernAreNoDawn)
{
	handler->onNewTurn();
	const int sight = hero->getSightRadius();
	give(hero, "core:spyglass", ArtifactPosition::MISC1);
	ASSERT_NO_FATAL_FAILURE(board());
	EXPECT_EQ(hero->getSightRadius(), sight);
	rehire({5, 5, 0});
	EXPECT_EQ(hero->getSightRadius(), sight);
	handler->onNewTurn();
	EXPECT_EQ(hero->getSightRadius(), sight + 1);
}

// Tired troops leave their hero a share of the daily Movement, and that share must not grow with
// boots that gave nothing today.
TEST_F(NewHorizonsMovementArtifactTest, BootsPutOnLaterDoNotChangeTheMeasureOfTheMarch)
{
	namespace march = newHorizonsMarchLeft;
	handler->onNewTurn();
	ASSERT_EQ(march::fullDailyMovement(*hero), own);
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	EXPECT_EQ(march::fullDailyMovement(*hero), own);
	EXPECT_EQ(march::limitedMovement(*hero, march::FULL / 2), own / 2);
	handler->onNewTurn();
	EXPECT_EQ(march::fullDailyMovement(*hero), own + 60);
	EXPECT_EQ(march::limitedMovement(*hero, march::FULL / 2), (own + 60) / 2);
}

TEST_F(NewHorizonsMovementArtifactTest, TheMarchIsMeasuredWithTheItemsThatARescaleCounted)
{
	namespace march = newHorizonsMarchLeft;
	handler->onNewTurn();
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	ASSERT_NO_FATAL_FAILURE(board());
	EXPECT_EQ(march::fullDailyMovement(*hero), own + 150);
}

TEST_F(NewHorizonsMovementArtifactTest, ItemsPutOnTodayAreNamedUntilTomorrow)
{
	namespace day = newHorizonsItemDay;
	handler->onNewTurn();
	give(hero, "core:spyglass", ArtifactPosition::MISC1);
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	give(hero, "core:crownOfTheSupremeMagi", ArtifactPosition::HEAD);
	EXPECT_TRUE(day::slotBeginsTomorrow(*hero, ArtifactPosition::MISC1));
	EXPECT_TRUE(day::slotBeginsTomorrow(*hero, ArtifactPosition::FEET));
	EXPECT_FALSE(day::slotBeginsTomorrow(*hero, ArtifactPosition::HEAD)) << "Attributes count at once";
	handler->onNewTurn();
	EXPECT_FALSE(day::slotBeginsTomorrow(*hero, ArtifactPosition::MISC1));
	EXPECT_FALSE(day::slotBeginsTomorrow(*hero, ArtifactPosition::FEET));
}

TEST_F(NewHorizonsMovementArtifactTest, PartsOfAnAssembledItemCountAsWorn)
{
	namespace day = newHorizonsItemDay;
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	handler->onNewTurn();
	const auto noted = hero->getItemDay().worn;
	ASSERT_TRUE(noted);
	for(const auto * key : {"core:admiralsHat", "core:seaCaptainsHat", "core:necklaceOfOceanGuidance"})
		EXPECT_TRUE(noted->contains(artifact(key))) << key;
	DisassembledArtifact apart;
	apart.al = ArtifactLocation(hero->id, ArtifactPosition::HEAD);
	handler->sendAndApply(apart);
	const auto worn = day::wornItems(*hero);
	EXPECT_FALSE(worn.contains(artifact("core:admiralsHat")));
	EXPECT_TRUE(worn.contains(artifact("core:seaCaptainsHat")));
	EXPECT_TRUE(worn.contains(artifact("core:necklaceOfOceanGuidance")));
	for(const auto & item : worn)
		EXPECT_FALSE(day::beginsTomorrow(*hero, item));
}

TEST_F(NewHorizonsMovementArtifactTest, ASaveWithoutTheNoteOfTheDawnCountsWhatIsWorn)
{
	handler->onNewTurn();
	const int sight = hero->getSightRadius();
	give(hero, "core:spyglass", ArtifactPosition::MISC1);
	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_ITEM_MOVEMENT;
	older.oser & *gameState();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadReplaySnapshot({older.extractBuffer(), ESerializationVersion::NEW_HORIZONS_ITEM_MOVEMENT});
	EXPECT_EQ(restored.getHero(hero->id)->getSightRadius(), sight + 1);
}

TEST_F(NewHorizonsMovementArtifactTest, WingsServeOneHeroADay)
{
	const auto flies = [](const CGHeroInstance * who) { return who->hasBonusOfType(BonusType::FLYING_MOVEMENT); };
	give(hero, "core:angelWings", ArtifactPosition::SHOULDERS);
	EXPECT_TRUE(flies(hero)) << "Found in the middle of the day, they work at once";
	move(hero, ArtifactPosition::SHOULDERS, other, ArtifactPosition::SHOULDERS);
	EXPECT_FALSE(flies(hero));
	EXPECT_FALSE(flies(other));
	move(other, ArtifactPosition::SHOULDERS, hero, ArtifactPosition::SHOULDERS);
	EXPECT_TRUE(flies(hero)) << "They still serve the first hero";
	takeOff(ArtifactPosition::SHOULDERS);
	EXPECT_FALSE(flies(hero));
	move(hero, ArtifactPosition::BACKPACK_START, hero, ArtifactPosition::SHOULDERS);
	EXPECT_TRUE(flies(hero));
	move(hero, ArtifactPosition::SHOULDERS, other, ArtifactPosition::SHOULDERS);
	EXPECT_FALSE(flies(other));
	handler->onNewTurn();
	EXPECT_TRUE(flies(other)) << "From the next dawn they serve the hero who wears them";
	move(other, ArtifactPosition::SHOULDERS, hero, ArtifactPosition::SHOULDERS);
	EXPECT_FALSE(flies(hero)) << "Worn at dawn counts as worn today";
}

TEST_F(NewHorizonsMovementArtifactTest, WingsCarriedInTheBackpackHaveServedNobody)
{
	give(hero, "core:angelWings", ArtifactPosition::BACKPACK_START);
	handler->onNewTurn();
	move(hero, ArtifactPosition::BACKPACK_START, other, ArtifactPosition::SHOULDERS);
	EXPECT_TRUE(other->hasBonusOfType(BonusType::FLYING_MOVEMENT));
}

TEST_F(NewHorizonsMovementArtifactTest, TwoPairsOfWingsServeTwoHeroes)
{
	give(hero, "core:angelWings", ArtifactPosition::SHOULDERS);
	give(other, "core:angelWings", ArtifactPosition::SHOULDERS);
	EXPECT_TRUE(hero->hasBonusOfType(BonusType::FLYING_MOVEMENT));
	EXPECT_TRUE(other->hasBonusOfType(BonusType::FLYING_MOVEMENT));
	BulkMoveArtifacts swap(PLAYER, hero->id, other->id, true);
	swap.artsPack0.emplace_back(ArtifactPosition::SHOULDERS, ArtifactPosition::SHOULDERS);
	swap.artsPack1.emplace_back(ArtifactPosition::SHOULDERS, ArtifactPosition::SHOULDERS);
	handler->sendAndApply(swap);
	EXPECT_FALSE(hero->hasBonusOfType(BonusType::FLYING_MOVEMENT));
	EXPECT_FALSE(other->hasBonusOfType(BonusType::FLYING_MOVEMENT));
}

TEST_F(NewHorizonsMovementArtifactTest, APartThatServedOneHeroServesNoOtherInsideAnAssembledItem)
{
	const auto freeBoarding = [](const CGHeroInstance * who) { return who->getTurnInfo(0)->hasFreeShipBoarding(); };
	const auto safeInWhirlpools = [](const CGHeroInstance * who) { return who->hasBonusOfType(BonusType::WHIRLPOOL_PROTECTION); };
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	EXPECT_TRUE(freeBoarding(hero));
	EXPECT_TRUE(safeInWhirlpools(hero));
	DisassembledArtifact apart;
	apart.al = ArtifactLocation(hero->id, ArtifactPosition::HEAD);
	handler->sendAndApply(apart);
	EXPECT_TRUE(safeInWhirlpools(hero));
	move(hero, ArtifactPosition::HEAD, other, ArtifactPosition::HEAD);
	give(other, "core:necklaceOfOceanGuidance", ArtifactPosition::NECK);
	EXPECT_FALSE(safeInWhirlpools(other));
	AssembledArtifact together;
	together.al = ArtifactLocation(other->id, ArtifactPosition::HEAD);
	together.artId = artifact("core:admiralsHat");
	handler->sendAndApply(together);
	ASSERT_TRUE(other->hasArt(artifact("core:admiralsHat"), true));
	EXPECT_FALSE(freeBoarding(other));
	EXPECT_FALSE(safeInWhirlpools(other));
	handler->onNewTurn();
	EXPECT_TRUE(freeBoarding(other));
	EXPECT_TRUE(safeInWhirlpools(other));
}

TEST_F(NewHorizonsMovementArtifactTest, WingsKnowAHeroWhoWasDismissedAndHiredAgain)
{
	give(hero, "core:angelWings", ArtifactPosition::SHOULDERS);
	move(hero, ArtifactPosition::SHOULDERS, other, ArtifactPosition::SHOULDERS);
	ASSERT_NO_FATAL_FAILURE(rehire({5, 5, 0}));
	EXPECT_FALSE(other->hasBonusOfType(BonusType::FLYING_MOVEMENT)) << "Dismissing the first hero frees nothing";
	move(other, ArtifactPosition::SHOULDERS, hero, ArtifactPosition::SHOULDERS);
	EXPECT_TRUE(hero->hasBonusOfType(BonusType::FLYING_MOVEMENT));
}

TEST_F(NewHorizonsMovementArtifactTest, ASaveKeepsTheHeroWhomWingsServeToday)
{
	give(hero, "core:angelWings", ArtifactPosition::SHOULDERS);
	move(hero, ArtifactPosition::SHOULDERS, other, ArtifactPosition::SHOULDERS);
	const auto snapshot = gameState()->saveReplaySnapshot();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadReplaySnapshot(snapshot);
	EXPECT_FALSE(restored.getHero(other->id)->hasBonusOfType(BonusType::FLYING_MOVEMENT));
	EXPECT_EQ(newHorizonsItemDay::servesAnother(*other, ArtifactPosition::SHOULDERS), hero->getHeroTypeID());
	EXPECT_FALSE(newHorizonsItemDay::servesAnother(*hero, ArtifactPosition::SHOULDERS).hasValue());
}

TEST(RewardMapFormat, KeepsTheShareOfMovementAboveTheLimit)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	Rewardable::Reward written;
	written.movePoints = 400;
	written.moveOverflowFactor = 50;
	written.manaOverflowFactor = 25;
	JsonNode data;
	JsonSerializer writer(nullptr, data);
	written.serializeJson(writer);
	Rewardable::Reward read;
	JsonDeserializer reader(nullptr, data);
	read.serializeJson(reader);
	EXPECT_EQ(read.moveOverflowFactor, 50);
	EXPECT_EQ(read.manaOverflowFactor, 25);

	data.Struct().erase("moveOverflowFactor");
	Rewardable::Reward silent;
	JsonDeserializer again(nullptr, data);
	silent.serializeJson(again);
	EXPECT_EQ(silent.moveOverflowFactor, 100) << "A map without the field keeps all of it";
}

TEST_F(NewHorizonsMovementArtifactTest, TheCostOfRemovalIsKnownBeforehand)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	give(hero, "core:crownOfTheSupremeMagi", ArtifactPosition::HEAD);
	handler->onNewTurn();
	hero->setNormalSpellPoints(hero->manaLimit());
	EXPECT_EQ(newHorizonsItemDay::movementCostOfRemoval(*hero, ArtifactPosition::FEET), 60);
	EXPECT_EQ(newHorizonsItemDay::manaCostOfRemoval(*hero, ArtifactPosition::FEET), 0);
	EXPECT_EQ(newHorizonsItemDay::movementCostOfRemoval(*hero, ArtifactPosition::HEAD), 0);
	const int promised = newHorizonsItemDay::manaCostOfRemoval(*hero, ArtifactPosition::HEAD);
	EXPECT_GT(promised, 0);
	const int before = hero->getNormalSpellPoints();
	takeOff(ArtifactPosition::HEAD);
	EXPECT_EQ(hero->getNormalSpellPoints(), before - promised);
	spend(own + 60 - 25);
	EXPECT_EQ(newHorizonsItemDay::movementCostOfRemoval(*hero, ArtifactPosition::FEET), 25);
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
