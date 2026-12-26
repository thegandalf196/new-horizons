/* Part of VCMI / New Horizons tests. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../serializer/UndeadArmyMarks.h"

#include "NewHorizonsItemFixture.h"
#include "../battles/FullGameSnapshotTypes.h"
#include "../../../lib/entities/artifact/HeroOutfits.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/networkPacks/ArtifactLocation.h"
#include "../../../lib/networkPacks/PacksForServer.h"
#include "../../../lib/serializer/CMemorySerializer.h"

namespace
{
class NoticeServer : public GameHandlerTestServer
{
public:
	using GameHandlerTestServer::GameHandlerTestServer;
	std::vector<std::string> notices;

	void applyPack(CPackForClient & pack) override
	{
		if(const auto * window = dynamic_cast<const InfoWindow *>(&pack))
			notices.push_back(window->text.toString(LIBRARY->staticTexts()));
		GameHandlerTestServer::applyPack(pack);
	}
};

/// A hero has two complete sets of worn items, and one command changes one for the other.
class HeroOutfitsTest : public NewHorizonsItemFixture
{
protected:
	std::unique_ptr<GameHandlerTestServer> makeServer() override
	{
		return std::make_unique<NoticeServer>(gameState(), PLAYER);
	}

	const std::vector<std::string> & notices() const
	{
		return static_cast<const NoticeServer &>(*server).notices;
	}

	void switchOutfit(const CGHeroInstance * who)
	{
		ASSERT_TRUE(handler->switchHeroOutfit(PLAYER, who->id));
	}

	void putOn(const CGHeroInstance * who, const char * key, ArtifactPosition slot)
	{
		const auto from = who->getArtPos(artifact(key), false, false);
		ASSERT_NE(from, ArtifactPosition::PRE_FIRST) << key;
		move(who, from, who, slot);
	}

	bool wears(const CGHeroInstance * who, const char * key, ArtifactPosition slot) const
	{
		const auto * item = who->getArt(slot);
		return item && item->getTypeId() == artifact(key);
	}

	/// Outfit I: boots of speed. Outfit II: the gloves. The hero wears outfit I.
	void bootsAndGloves()
	{
		give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
		switchOutfit(hero);
		takeOff(ArtifactPosition::FEET);
		give(hero, "core:equestriansGloves", ArtifactPosition::RIGHT_RING);
		switchOutfit(hero);
	}

	void limitBackpack(int size)
	{
		map()->overrideGameSetting(EGameSettings::HEROES_BACKPACK_CAP, JsonNode(size));
		ASSERT_EQ(gameState()->getSettings().getInteger(EGameSettings::HEROES_BACKPACK_CAP), size);
	}
};
}

TEST_F(HeroOutfitsTest, TheSecondOutfitBeginsAsACopyOfTheFirst)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	EXPECT_FALSE(hero->getOutfits().secondWorn);
	switchOutfit(hero);
	EXPECT_TRUE(hero->getOutfits().secondWorn);
	EXPECT_TRUE(wears(hero, "core:bootsOfSpeed", ArtifactPosition::FEET));
	EXPECT_EQ(hero->movementPointsRemaining(), own + 30) << "Nothing came off";
	EXPECT_TRUE(notices().empty());
}

TEST_F(HeroOutfitsTest, TheSwitchExchangesCompleteSets)
{
	bootsAndGloves();
	EXPECT_TRUE(wears(hero, "core:bootsOfSpeed", ArtifactPosition::FEET));
	EXPECT_EQ(hero->getArt(ArtifactPosition::RIGHT_RING), nullptr);
	EXPECT_EQ(hero->artifactsInBackpack.size(), 1u);
	switchOutfit(hero);
	EXPECT_EQ(hero->getArt(ArtifactPosition::FEET), nullptr);
	EXPECT_TRUE(wears(hero, "core:equestriansGloves", ArtifactPosition::RIGHT_RING));
	EXPECT_EQ(hero->artifactsInBackpack.size(), 1u);
	EXPECT_FALSE(other->getOutfits().secondWorn) << "Every hero has outfits of their own";
}

TEST_F(HeroOutfitsTest, AnOutfitRemembersTheVeryItem)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	const auto first = hero->getArt(ArtifactPosition::FEET)->getId();
	switchOutfit(hero);
	takeOff(ArtifactPosition::FEET);
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	const auto second = hero->getArt(ArtifactPosition::FEET)->getId();
	ASSERT_NE(first, second);
	switchOutfit(hero);
	EXPECT_EQ(hero->getArt(ArtifactPosition::FEET)->getId(), first);
	switchOutfit(hero);
	EXPECT_EQ(hero->getArt(ArtifactPosition::FEET)->getId(), second);
}

TEST_F(HeroOutfitsTest, SwitchingCostsWhatTakingTheItemsOffByHandCosts)
{
	bootsAndGloves();
	handler->onNewTurn();
	ASSERT_EQ(hero->movementPointsRemaining(), own + 30);
	spend(20);
	switchOutfit(hero);
	EXPECT_EQ(hero->movementPointsRemaining(), own - 20) << "The gloves take another place and cover nothing";
	switchOutfit(hero);
	EXPECT_EQ(hero->movementPointsRemaining(), own - 20) << "Switching back restores nothing";
	handler->onNewTurn();
	EXPECT_EQ(hero->movementPointsRemaining(), own + 30);
}

TEST_F(HeroOutfitsTest, AnEqualItemInTheSamePlaceCoversTheLossAsItDoesByHand)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	switchOutfit(hero);
	takeOff(ArtifactPosition::FEET);
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	handler->onNewTurn();
	switchOutfit(hero);
	EXPECT_EQ(hero->movementPointsRemaining(), own + 30);
	takeOff(ArtifactPosition::FEET);
	EXPECT_EQ(hero->movementPointsRemaining(), own);
}

TEST_F(HeroOutfitsTest, AnItemThatIsGoneLeavesItsPlaceEmptyAndIsNamedOnce)
{
	bootsAndGloves();
	const auto gloves = hero->getArtPos(artifact("core:equestriansGloves"), false, false);
	move(hero, gloves, other, ArtifactPosition::BACKPACK_START);
	switchOutfit(hero);
	EXPECT_EQ(hero->getArt(ArtifactPosition::RIGHT_RING), nullptr);
	EXPECT_EQ(hero->getArt(ArtifactPosition::FEET), nullptr);
	EXPECT_TRUE(hero->getOutfits().secondWorn);
	ASSERT_EQ(notices().size(), 1u);
	EXPECT_NE(notices().front().find("outfit II"), std::string::npos) << notices().front();
	EXPECT_NE(notices().front().find(": 1."), std::string::npos) << notices().front();
	switchOutfit(hero);
	switchOutfit(hero);
	EXPECT_EQ(notices().size(), 1u);
}

TEST_F(HeroOutfitsTest, AnAssembledItemChangesPlacesWithSimpleOnes)
{
	give(hero, "core:helmOfChaos", ArtifactPosition::HEAD);
	give(hero, "core:pendantOfDispassion", ArtifactPosition::NECK);
	switchOutfit(hero);
	takeOff(ArtifactPosition::HEAD);
	takeOff(ArtifactPosition::NECK);
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	ASSERT_TRUE(hero->getSlot(ArtifactPosition::NECK)->locked);
	switchOutfit(hero);
	EXPECT_TRUE(wears(hero, "core:helmOfChaos", ArtifactPosition::HEAD));
	EXPECT_TRUE(wears(hero, "core:pendantOfDispassion", ArtifactPosition::NECK));
	switchOutfit(hero);
	EXPECT_TRUE(wears(hero, "core:admiralsHat", ArtifactPosition::HEAD));
	EXPECT_TRUE(hero->getSlot(ArtifactPosition::NECK)->locked);
	EXPECT_EQ(hero->artifactsInBackpack.size(), 2u);
	EXPECT_TRUE(notices().empty());
}

TEST_F(HeroOutfitsTest, AnItemTakenApartOrBuiltIntoAnotherOneIsGone)
{
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	switchOutfit(hero);
	DisassembledArtifact apart;
	apart.al = ArtifactLocation(hero->id, ArtifactPosition::HEAD);
	handler->sendAndApply(apart);
	switchOutfit(hero);
	EXPECT_EQ(hero->getArt(ArtifactPosition::HEAD), nullptr);
	EXPECT_EQ(hero->artifactsInBackpack.size(), 2u);
	EXPECT_EQ(notices().size(), 1u);
}

TEST_F(HeroOutfitsTest, AnItemWithoutAFreePlaceStaysInTheBackpack)
{
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	give(hero, "core:pendantOfDispassion", ArtifactPosition::BACKPACK_START);
	HeroOutfits::Items wanted = newHorizonsOutfits::wornNow(*hero);
	wanted[ArtifactPosition::NECK] = hero->getArt(ArtifactPosition::BACKPACK_START)->getId();
	const auto plan = newHorizonsOutfits::plan(*hero, wanted);
	EXPECT_EQ(plan.unplaced, 1);
	EXPECT_EQ(plan.missing, 0);
	EXPECT_TRUE(plan.moves.empty());
	ASSERT_TRUE(handler->dressHero(PLAYER, *hero, plan, "new-horizons.outfit.name", "II"));
	ASSERT_EQ(notices().size(), 1u);
	EXPECT_NE(notices().front().find("Items of outfit II for which "), std::string::npos) << notices().front();
	EXPECT_NE(notices().front().find(" has no free place: 1."), std::string::npos) << notices().front();
}

TEST_F(HeroOutfitsTest, TwoRingsChangePlacesWithoutAThirdPlace)
{
	give(hero, "core:equestriansGloves", ArtifactPosition::RIGHT_RING);
	give(hero, "core:ringOfLife", ArtifactPosition::BACKPACK_START);
	HeroOutfits::Items wanted;
	wanted[ArtifactPosition::RIGHT_RING] = hero->getArt(ArtifactPosition::BACKPACK_START)->getId();
	wanted[ArtifactPosition::LEFT_RING] = hero->getArt(ArtifactPosition::RIGHT_RING)->getId();
	const auto plan = newHorizonsOutfits::plan(*hero, wanted);
	EXPECT_EQ(plan.unplaced, 0);
	EXPECT_EQ(plan.moves.size(), 2u);
}

TEST_F(HeroOutfitsTest, AFullBackpackStopsTheSwitchAndSaysSo)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::BACKPACK_START);
	switchOutfit(hero);
	give(hero, "core:equestriansGloves", ArtifactPosition::RIGHT_RING);
	limitBackpack(1);
	switchOutfit(hero);
	EXPECT_TRUE(hero->getOutfits().secondWorn);
	EXPECT_TRUE(wears(hero, "core:equestriansGloves", ArtifactPosition::RIGHT_RING));
	ASSERT_EQ(notices().size(), 1u);
	EXPECT_NE(notices().front().find(" has no room in the backpack to put on outfit I."), std::string::npos) << notices().front();
}

TEST_F(HeroOutfitsTest, ASaveKeepsBothOutfitsAndAnOlderOneHasNone)
{
	bootsAndGloves();
	switchOutfit(hero);
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadReplaySnapshot(gameState()->saveReplaySnapshot());
	const auto & kept = restored.getHero(hero->id)->getOutfits();
	EXPECT_TRUE(kept.secondWorn);
	EXPECT_EQ(kept.other, hero->getOutfits().other);

	historicalWorldTest::dropUndeadArmyMarks(*gameState());
	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_ITEM_MOVEMENT;
	older.oser & *gameState();
	CGameState old;
	old.preInit(LIBRARY);
	old.loadReplaySnapshot({older.extractBuffer(), ESerializationVersion::NEW_HORIZONS_ITEM_MOVEMENT});
	EXPECT_FALSE(old.getHero(hero->id)->getOutfits().secondWorn);
	EXPECT_FALSE(old.getHero(hero->id)->getOutfits().other);
}

TEST_F(HeroOutfitsTest, WingsPutOnByTheSwitchServeOneHeroADay)
{
	const auto flies = [](const CGHeroInstance * who) { return who->hasBonusOfType(BonusType::FLYING_MOVEMENT); };
	give(hero, "core:angelWings", ArtifactPosition::SHOULDERS);
	switchOutfit(hero);
	takeOff(ArtifactPosition::SHOULDERS);
	switchOutfit(hero);
	EXPECT_TRUE(flies(hero));
	move(hero, ArtifactPosition::SHOULDERS, other, ArtifactPosition::SHOULDERS);
	switchOutfit(other);
	move(other, ArtifactPosition::SHOULDERS, other, ArtifactPosition::BACKPACK_START);
	switchOutfit(other);
	ASSERT_TRUE(wears(other, "core:angelWings", ArtifactPosition::SHOULDERS));
	EXPECT_FALSE(flies(other));
	handler->onNewTurn();
	EXPECT_TRUE(flies(other));
}

TEST_F(HeroOutfitsTest, TitansThunderBringsItsSpellBook)
{
	hero->removeSpellbook();
	ASSERT_FALSE(hero->hasSpellbook());
	give(hero, "core:titansThunder", ArtifactPosition::BACKPACK_START);
	HeroOutfitChanged ready;
	ready.hero = hero->id;
	ready.outfits.other = HeroOutfits::Items{{ArtifactPosition::RIGHT_HAND, hero->getArt(ArtifactPosition::BACKPACK_START)->getId()}};
	handler->sendAndApply(ready);
	switchOutfit(hero);
	EXPECT_TRUE(wears(hero, "core:titansThunder", ArtifactPosition::RIGHT_HAND));
	EXPECT_TRUE(hero->hasSpellbook());
}

TEST_F(HeroOutfitsTest, AnItemOnTheCursorStopsTheSwitch)
{
	bootsAndGloves();
	move(hero, ArtifactPosition::FEET, hero, ArtifactPosition::TRANSITION_POS);
	EXPECT_FALSE(handler->switchHeroOutfit(PLAYER, hero->id));
	EXPECT_FALSE(hero->getOutfits().secondWorn);
}

TEST_F(HeroOutfitsTest, OnlyTheOwnerSwitchesAndOnlyOnTheirTurn)
{
	bootsAndGloves();
	const auto request = [&](ObjectInstanceID target)
	{
		SwitchHeroOutfit pack;
		pack.hero = target;
		pack.player = PLAYER;
		pack.requestID = 1;
		handler->handleReceivedPack(GameConnectionID::FIRST_CONNECTION, pack);
	};
	gameState()->actingPlayers.clear();
	request(hero->id);
	EXPECT_FALSE(hero->getOutfits().secondWorn) << "Not on another player's turn";
	gameState()->actingPlayers.insert(PLAYER);
	const auto * enemy = findHeroAt({20, 20, 0});
	request(enemy->id);
	EXPECT_FALSE(enemy->getOutfits().secondWorn);
	request(hero->id);
	EXPECT_TRUE(hero->getOutfits().secondWorn);
	EXPECT_TRUE(wears(hero, "core:equestriansGloves", ArtifactPosition::RIGHT_RING));
}

TEST_F(HeroOutfitsTest, ACostumeFollowsTheSamePlanAndNamesWhatIsMissing)
{
	give(hero, "core:bootsOfSpeed", ArtifactPosition::FEET);
	give(hero, "core:admiralsHat", ArtifactPosition::HEAD);
	ASSERT_TRUE(handler->saveArtifactsCostume(PLAYER, hero->id, 3));
	takeOff(ArtifactPosition::HEAD);
	give(hero, "core:pendantOfDispassion", ArtifactPosition::NECK);
	move(hero, ArtifactPosition::FEET, other, ArtifactPosition::FEET);
	ASSERT_TRUE(handler->switchArtifactsCostume(PLAYER, hero->id, 3));
	EXPECT_TRUE(wears(hero, "core:admiralsHat", ArtifactPosition::HEAD));
	EXPECT_EQ(hero->getArt(ArtifactPosition::FEET), nullptr);
	ASSERT_EQ(notices().size(), 1u);
	EXPECT_NE(notices().front().find("costume 3"), std::string::npos) << notices().front();
}

TEST_F(HeroOutfitsTest, TheSightWatchFollowsSwitchesDawnAndItemsPassedOn)
{
	auto & watch = gameState()->sightWatch;
	watch.start(*gameState(), SightWatch::Stage::COUNT);
	const auto team = gameState()->getPlayerState(PLAYER)->team;
	const int bare = hero->getSightRadius();
	const int3 edge = hero->getSightCenter() + int3(bare + 3, 0, 0);
	const int others = watch.watchers(team, edge);
	const auto check = [&](const char * when, int watching)
	{
		EXPECT_EQ(watch.watchers(team, edge), others + watching) << when;
		EXPECT_EQ(watch.rebuild(*gameState()), 0u) << when;
	};

	give(hero, "core:spyglass", ArtifactPosition::MISC1);
	check("put on during the day", 0);
	handler->onNewTurn();
	ASSERT_EQ(hero->getSightRadius(), bare + 3);
	check("worn at dawn", 1);
	switchOutfit(hero);
	takeOff(ArtifactPosition::MISC1);
	give(hero, "core:angelWings", ArtifactPosition::SHOULDERS);
	check("taken off by hand", 0);
	switchOutfit(hero);
	check("put back by the switch", 1);
	switchOutfit(hero);
	check("taken off by the switch", 0);
	move(hero, ArtifactPosition::SHOULDERS, other, ArtifactPosition::SHOULDERS);
	check("wings that serve the first hero", 0);
	handler->onNewTurn();
	check("the next dawn, without the spyglass", 0);
	switchOutfit(hero);
	check("put on by the switch after dawn", 0);
	handler->onNewTurn();
	check("counted from the dawn after it", 1);
}
