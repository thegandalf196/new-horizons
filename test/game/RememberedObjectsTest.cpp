/*
 * RememberedObjectsTest.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "../mock/TinyMapGameTest.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjectConstructors/AObjectTypeHandler.h"
#include "../../lib/mapObjectConstructors/CObjectClassesHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/ObjectTemplate.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/CPathfinder.h"
#include "../../lib/pathfinder/PathfinderOptions.h"

/// Red explored the whole map at first and watches little of it. Every step is also compared
/// with the independent memory of newHorizons.sightWatchCheck.
class RememberedObjectsTest : public TinyMapGameTest
{
protected:
	static constexpr PlayerColor RED = PlayerColor(0);
	static constexpr PlayerColor BLUE = PlayerColor(1);
	static constexpr int3 MINE = int3(50, 20, 0);
	static constexpr int3 GOLD = int3(20, 50, 0);
	static constexpr int3 WOLVES = int3(35, 60, 0);
	SightWatch::Stage stage = SightWatch::Stage::COUNT;

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		setCheck(true);
	}

	void TearDown() override
	{
		setCheck(false);
		TinyMapGameTest::TearDown();
	}

	static void setCheck(bool on)
	{
		Settings stored = settings.write["newHorizons"]["sightWatchCheck"];
		stored->Bool() = on;
	}

	void begin(bool explored = true)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(72, true)
			.playerActive(RED).playerActive(BLUE)
			.randomTown({12, 12, 0}, RED).randomTown({60, 60, 0}, BLUE)
			.hero({30, 30, 0}, HeroTypeID(0), RED).hero({40, 55, 0}, HeroTypeID(20), BLUE)
			.mine(MINE, MapObjectSubID(0), PlayerColor::NEUTRAL)
			.resource(GOLD, GameResID::GOLD, 500)
			.monster(WOLVES, CreatureID(4), 10);
		ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
		if(explored)
			revealMap(RED);
		restart();
	}

	void restart()
	{
		gameState()->sightWatch.start(*gameState(), stage);
		gameState()->rememberedObjects.start(*gameState());
		gameState()->heroSightings.start(*gameState());
	}

	void applyAndCheck(CPackForClient & pack, const std::string & step)
	{
		gameState()->apply(pack);
		EXPECT_EQ(gameState()->rememberedObjects.verify(*gameState(), step), 0) << step;
	}

	const RememberedObjects::Records & differences(PlayerColor player) const
	{
		return gameState()->rememberedObjects.differences(gameState()->players.at(player).team);
	}

	/// The recorded picture; fails when there is no record or it says that the object is not known.
	ObjectPicture remembered(ObjectInstanceID id) const
	{
		const auto record = differences(RED).find(id);
		if(record == differences(RED).end() || !record->second)
			throw std::runtime_error("No remembered picture");
		return *record->second;
	}

	void setProperty(ObjectInstanceID id, ObjProperty what, ObjPropertyID value)
	{
		SetObjectProperty pack;
		pack.id = id;
		pack.what = what;
		pack.identifier = value;
		applyAndCheck(pack, "property of " + std::to_string(id.getNum()));
	}

	void setOwner(ObjectInstanceID id, PlayerColor owner) { setProperty(id, ObjProperty::OWNER, ObjPropertyID(owner)); }

	void remove(ObjectInstanceID id)
	{
		RemoveObject pack(id, BLUE);
		applyAndCheck(pack, "removal of " + std::to_string(id.getNum()));
	}

	/// Put the hero so that it stands on the tile.
	void place(PlayerColor player, const int3 & tile)
	{
		const auto * hero = gameState()->players.at(player).getHeroes().front(); // the map of the fixture is gone after a load
		TryMoveHero pack;
		pack.id = hero->id;
		pack.start = hero->anchorPos();
		pack.end = hero->convertFromVisitablePos(tile);
		pack.result = TryMoveHero::TELEPORTATION;
		applyAndCheck(pack, "hero at " + tile.toString());
	}

	ObjectInstanceID spawn(const int3 & tile)
	{
		const auto handler = LIBRARY->objtypeh->getHandlerFor(Obj::MONSTER, CreatureID(5));
		NewObject pack;
		pack.newObject = handler->create(gameState().get(), handler->getTemplates().front());
		gameState()->getMap().generateUniqueInstanceName(pack.newObject.get());
		pack.newObject->setAnchorPos(tile + pack.newObject->getVisitableOffset());
		applyAndCheck(pack, "new object at " + tile.toString());
		return pack.newObject->id;
	}

	void uncover(const std::set<int3> & tiles, ETileVisibility mode = ETileVisibility::REVEALED)
	{
		FoWChange pack;
		pack.player = RED;
		pack.mode = mode;
		pack.tiles = tiles;
		applyAndCheck(pack, mode == ETileVisibility::REVEALED ? "uncovered land" : "hidden land");
	}
};

TEST_F(RememberedObjectsTest, AFlagStaysAsLastSeenUntilThePlaceIsSeenAgain)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	EXPECT_TRUE(differences(RED).empty());

	setOwner(mine, BLUE);
	EXPECT_EQ(remembered(mine).owner, PlayerColor::NEUTRAL);
	EXPECT_EQ(remembered(mine).type, Obj(Obj::MINE));
	EXPECT_TRUE(differences(BLUE).empty()) << "the owner watches it";

	place(RED, MINE + int3(0, 2, 0));
	EXPECT_TRUE(differences(RED).empty());
	place(RED, {30, 30, 0});
	EXPECT_TRUE(differences(RED).empty()) << "going away changes nothing";

	setOwner(mine, PlayerColor::NEUTRAL);
	EXPECT_EQ(remembered(mine).owner, BLUE);
	setOwner(mine, RED);
	EXPECT_TRUE(differences(RED).empty()) << "an own object is watched";
}

TEST_F(RememberedObjectsTest, TheOldestUnseenPictureCountsAndMayComeTrueAgain)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	setOwner(mine, BLUE);
	const auto town = gameState()->players.at(BLUE).getTowns().front()->id;
	setOwner(town, PlayerColor::NEUTRAL);
	EXPECT_EQ(remembered(town).owner, BLUE);
	setOwner(town, BLUE);
	EXPECT_EQ(differences(RED).size(), 1);
	EXPECT_EQ(remembered(mine).owner, PlayerColor::NEUTRAL);
}

TEST_F(RememberedObjectsTest, TheLoserOfAMineKnowsWhoTookIt)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	setOwner(mine, RED);
	setOwner(mine, BLUE);
	EXPECT_TRUE(differences(RED).empty());
	setOwner(mine, PlayerColor::NEUTRAL);
	EXPECT_EQ(remembered(mine).owner, BLUE) << "what happens later is out of sight";
}

TEST_F(RememberedObjectsTest, ARemovedObjectIsRememberedUntilItsEmptyPlaceIsSeen)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto gold = findObjectAt(GOLD)->id;
	const auto wolves = findObjectAt(WOLVES)->id;
	remove(gold);
	remove(wolves);
	EXPECT_EQ(gameState()->getObjInstance(gold), nullptr);
	EXPECT_EQ(remembered(gold).type, Obj(Obj::RESOURCE));
	EXPECT_EQ(remembered(wolves).subtype.getNum(), 4);
	const auto tiles = remembered(gold).coveredTiles(*gameState());
	EXPECT_TRUE(vstd::contains(tiles, GOLD));

	place(RED, GOLD + int3(1, 0, 0));
	EXPECT_EQ(differences(RED).size(), 1);
	EXPECT_FALSE(differences(RED).contains(gold));
}

TEST_F(RememberedObjectsTest, AnObjectRemovedInSightIsGone)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	place(RED, GOLD + int3(1, 0, 0));
	remove(findObjectAt(GOLD)->id);
	EXPECT_TRUE(differences(RED).empty());
}

TEST_F(RememberedObjectsTest, ANewObjectIsUnknownUntilSeen)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto unseen = spawn({20, 20, 0});
	ASSERT_TRUE(differences(RED).contains(unseen));
	EXPECT_FALSE(differences(RED).at(unseen).has_value());
	const auto seen = spawn({31, 31, 0});
	EXPECT_FALSE(differences(RED).contains(seen));

	const auto another = spawn({25, 60, 0});
	remove(another);
	EXPECT_FALSE(differences(RED).contains(another)) << "came and went unseen";
	place(RED, {21, 22, 0});
	EXPECT_TRUE(differences(RED).empty());
}

TEST_F(RememberedObjectsTest, AMovedObjectIsMissedAtItsOldPlace)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto wolves = findObjectAt(WOLVES)->id;
	const auto moveTo = [&](const int3 & tile)
	{
		ChangeObjPos pack;
		pack.objid = wolves;
		pack.nPos = tile;
		applyAndCheck(pack, "moved to " + tile.toString());
	};
	moveTo({20, 20, 0});
	EXPECT_NE(remembered(wolves).anchor, gameState()->getObjInstance(wolves)->anchorPos());

	place(RED, WOLVES + int3(0, 2, 0));
	ASSERT_TRUE(differences(RED).contains(wolves));
	EXPECT_FALSE(differences(RED).at(wolves).has_value()) << "gone, and nobody told where to";
	place(RED, {21, 22, 0});
	EXPECT_TRUE(differences(RED).empty());

	place(RED, {30, 30, 0});
	moveTo(WOLVES);
	place(RED, WOLVES + int3(0, 2, 0));
	EXPECT_TRUE(differences(RED).empty()) << "found at the new place first";
}

TEST_F(RememberedObjectsTest, APassingLookBringsTheMemoryUpToDate)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	setOwner(mine, BLUE);
	setOwner(mine, PlayerColor::NEUTRAL);
	setOwner(mine, BLUE);
	ASSERT_EQ(differences(RED).size(), 1);
	uncover({GOLD});
	EXPECT_EQ(differences(RED).size(), 1);
	uncover({findObjectAt(MINE)->visitablePos()});
	EXPECT_TRUE(differences(RED).empty());
	setOwner(mine, PlayerColor::NEUTRAL);
	EXPECT_EQ(remembered(mine).owner, BLUE);
}

TEST_F(RememberedObjectsTest, NothingIsRememberedOfUnexploredLand)
{
	ASSERT_NO_FATAL_FAILURE(begin(false));
	const auto mine = findObjectAt(MINE)->id;
	setOwner(mine, BLUE);
	remove(findObjectAt(GOLD)->id);
	EXPECT_TRUE(differences(RED).empty());

	uncover({findObjectAt(MINE)->visitablePos()});
	setOwner(mine, PlayerColor::NEUTRAL);
	EXPECT_EQ(remembered(mine).owner, BLUE);
}

TEST_F(RememberedObjectsTest, LandThatTurnsBlackAgainIsForgotten)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	const auto gold = findObjectAt(GOLD)->id;
	const auto tilesOf = [&](ObjectInstanceID id)
	{
		const auto tiles = RememberedObjects::livePicture(*gameState(), id)->coveredTiles(*gameState());
		return std::set<int3>(tiles.begin(), tiles.end());
	};
	auto land = tilesOf(mine);
	land.merge(tilesOf(gold));
	setOwner(mine, BLUE);
	remove(gold);
	ASSERT_EQ(differences(RED).size(), 2);

	uncover(land, ETileVisibility::HIDDEN);
	EXPECT_TRUE(differences(RED).empty());
	setOwner(mine, PlayerColor::NEUTRAL);
	EXPECT_TRUE(differences(RED).empty());

	uncover(land);
	EXPECT_TRUE(differences(RED).empty());
	setOwner(mine, BLUE);
	EXPECT_EQ(remembered(mine).owner, PlayerColor::NEUTRAL);
}

TEST_F(RememberedObjectsTest, TheEndOfADarknessShowsWhatChangedInIt)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	auto & watch = gameState()->sightWatch;
	const TeamID red = gameState()->players.at(RED).team;
	const auto beginDay = [&](int day)
	{
		NewTurn pack;
		pack.day = day;
		applyAndCheck(pack, "day " + std::to_string(day));
	};
	watch.darkenUntil({TeamID::NO_TEAM, MINE, 6}, 3);
	watch.watchUntil({red, MINE + int3(5, 0, 0), 9}, 9);
	beginDay(2);
	setOwner(mine, BLUE);
	ASSERT_EQ(remembered(mine).owner, PlayerColor::NEUTRAL);
	beginDay(3);
	EXPECT_EQ(differences(RED).size(), 1);
	beginDay(4);
	EXPECT_TRUE(differences(RED).empty());
}

TEST_F(RememberedObjectsTest, TheRevisionChangesOnlyWithTheMemory)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	const auto revision = [&](PlayerColor player) { return gameState()->rememberedObjects.getRevision(gameState()->players.at(player).team); };
	const auto atFirst = revision(RED);
	place(RED, {31, 31, 0});
	EXPECT_EQ(revision(RED), atFirst);
	const auto blueAtFirst = revision(BLUE);
	setOwner(mine, BLUE);
	const auto taken = revision(RED);
	EXPECT_NE(taken, atFirst);
	EXPECT_EQ(revision(BLUE), blueAtFirst) << "blue never saw the mine";
	uncover({findObjectAt(MINE)->visitablePos()});
	EXPECT_NE(revision(RED), taken);
	const auto known = revision(RED);
	restart();
	EXPECT_NE(revision(RED), known);
}

TEST_F(RememberedObjectsTest, TheWallsOfATownAreRemembered)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto * town = gameState()->players.at(BLUE).getTowns().front();
	const auto rebuild = [&](const std::set<BuildingID> & razed, const std::set<BuildingID> & built)
	{
		RazeStructures raze;
		raze.tid = town->id;
		for(const auto building : razed)
			if(town->hasBuilt(building))
				raze.bid.insert(building);
		applyAndCheck(raze, "razed");
		NewStructures build;
		build.tid = town->id;
		build.bid = built;
		applyAndCheck(build, "built");
	};
	rebuild({BuildingID::FORT, BuildingID::CITADEL, BuildingID::CASTLE}, {});
	restart();
	const auto village = town->appearance;
	rebuild({}, {BuildingID::TAVERN});
	EXPECT_TRUE(differences(RED).empty()) << "looks the same from outside";
	rebuild({}, {BuildingID::FORT});
	ASSERT_NE(town->appearance, village);
	EXPECT_EQ(remembered(town->id).appearance, village);
}

TEST_F(RememberedObjectsTest, HeroesLeaveNoPicture)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto hero = findHeroByOwner(BLUE)->id;
	place(BLUE, {45, 50, 0});
	remove(hero);
	EXPECT_TRUE(differences(RED).empty());
}

TEST_F(RememberedObjectsTest, OnlyTheSightWatchKeepsAndSavesRecords)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	setOwner(mine, BLUE);
	ASSERT_EQ(differences(RED).size(), 1);
	const auto size = gameState()->saveToMemory().size();
	restart();
	EXPECT_TRUE(differences(RED).empty());
	EXPECT_LT(gameState()->saveToMemory().size(), size);

	stage = SightWatch::Stage::OFF;
	restart();
	setOwner(mine, PlayerColor::NEUTRAL);
	EXPECT_TRUE(differences(RED).empty());
}

TEST_F(RememberedObjectsTest, TheCheckFindsAChangeWithoutAPack)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	findObjectAt(MINE)->setOwner(BLUE);
	EXPECT_EQ(gameState()->rememberedObjects.verify(*gameState(), "forgotten hook"), 1);
}

/// The same game while the sight watch conceals: players are answered from what they remember.
class RememberedMapTest : public RememberedObjectsTest
{
protected:
	std::shared_ptr<CCallback> red;

	void begin()
	{
		stage = SightWatch::Stage::CONCEAL;
		ASSERT_NO_FATAL_FAILURE(RememberedObjectsTest::begin());
		red = makeCallback(RED);
	}

	std::vector<ObjectInstanceID> known(const int3 & tile) const
	{
		std::vector<ObjectInstanceID> result;
		for(const auto * object : red->getVisitableObjs(tile))
			result.push_back(object->id);
		return result;
	}

	bool lists(ObjectInstanceID id) const
	{
		return std::ranges::any_of(red->getAllVisitableObjs(), [&](const auto * object) { return object->id == id; });
	}

	/// How the player's route search sees the tile. Both kinds of search must agree.
	EPathAccessibility access(const int3 & tile) const
	{
		const auto * hero = findHeroByOwner(RED);
		CPathsInfo whole(red->getMapSize(), hero);
		red->calculatePaths(std::make_shared<SingleHeroPathfinderConfig>(whole, *red, hero));
		CPathsInfo stepped(red->getMapSize(), hero);
		const auto search = red->beginPaths(std::make_shared<SingleHeroPathfinderConfig>(stepped, *red, hero));
		while(search->step())
			;
		const auto result = whole.getNode(tile, EPathfindingLayer::LAND)->accessible;
		EXPECT_EQ(stepped.getNode(tile, EPathfindingLayer::LAND)->accessible, result);
		return result;
	}
};

TEST_F(RememberedMapTest, APlayerIsToldTheOwnerLastSeen)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	const auto town = gameState()->players.at(BLUE).getTowns().front()->id;
	setOwner(mine, BLUE);
	setOwner(town, PlayerColor::NEUTRAL);
	EXPECT_EQ(red->getObj(mine)->getOwner(), PlayerColor::NEUTRAL);
	EXPECT_EQ(red->getTown(town)->getOwner(), BLUE);
	EXPECT_EQ(makeCallback(BLUE)->getObj(mine)->getOwner(), BLUE);
	EXPECT_EQ(gameState()->getObjInstance(mine)->getOwner(), BLUE) << "the game itself goes on";

	place(RED, MINE + int3(0, 2, 0));
	EXPECT_EQ(red->getObj(mine), gameState()->getObjInstance(mine));
}

TEST_F(RememberedMapTest, WhatWasTakenOutOfSightIsStillThereForThePlayer)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto gold = findObjectAt(GOLD)->id;
	const auto before = access(GOLD);
	ASSERT_NE(before, EPathAccessibility::ACCESSIBLE);
	remove(gold);
	ASSERT_NE(red->getObj(gold, false), nullptr);
	EXPECT_EQ(red->getObj(gold)->ID, Obj(Obj::RESOURCE));
	EXPECT_EQ(known(GOLD), std::vector{gold});
	EXPECT_TRUE(lists(gold));
	EXPECT_EQ(access(GOLD), before);
	EXPECT_EQ(gameState()->getTile(GOLD)->visitableObjects.size(), 0);

	place(RED, GOLD + int3(1, 0, 0));
	EXPECT_EQ(red->getObj(gold, false), nullptr);
	EXPECT_TRUE(known(GOLD).empty());
	EXPECT_FALSE(lists(gold));
	EXPECT_EQ(access(GOLD), EPathAccessibility::ACCESSIBLE);
}

TEST_F(RememberedMapTest, ABeatenGuardStillHoldsItsGroundAndANewOneIsNoWarning)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const int3 beside = WOLVES + int3(1, 1, 0);
	const auto wolves = findObjectAt(WOLVES)->id;
	ASSERT_EQ(access(beside), EPathAccessibility::GUARDED);
	remove(wolves);
	EXPECT_EQ(red->guardingCreaturePosition(beside), WOLVES);
	ASSERT_EQ(red->getGuardingCreatures(beside).size(), 1);
	EXPECT_EQ(red->getGuardingCreatures(beside).front()->id, wolves);
	EXPECT_EQ(access(beside), EPathAccessibility::GUARDED);
	EXPECT_TRUE(gameState()->guardingCreatures(beside).empty());

	const int3 ambush(20, 20, 0);
	const auto unseen = spawn(ambush);
	EXPECT_EQ(red->getObj(unseen, false), nullptr);
	EXPECT_FALSE(lists(unseen));
	EXPECT_TRUE(red->getGuardingCreatures(ambush + int3(1, 1, 0)).empty());
	EXPECT_EQ(access(ambush), EPathAccessibility::ACCESSIBLE);
	EXPECT_FALSE(gameState()->guardingCreatures(ambush + int3(1, 1, 0)).empty());

	place(RED, ambush + int3(1, 2, 0));
	EXPECT_TRUE(lists(unseen));
	EXPECT_FALSE(red->getGuardingCreatures(ambush + int3(1, 1, 0)).empty());
}

TEST_F(RememberedMapTest, AHeroOutOfSightStandsInNobodysWay)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * enemy = findHeroByOwner(BLUE);
	const int3 far(45, 50, 0);
	place(BLUE, far);
	EXPECT_TRUE(known(far).empty());
	EXPECT_TRUE(red->getTile(far)->blockingObjects.empty());
	EXPECT_EQ(access(far), EPathAccessibility::ACCESSIBLE);
	EXPECT_EQ(gameState()->getTile(far)->visitableObjects.size(), 1);

	const auto revision = red->getMemoryRevision();
	place(BLUE, far + int3(1, 0, 0));
	EXPECT_EQ(red->getMemoryRevision(), revision) << "nobody notices";
	place(RED, far + int3(0, 2, 0));
	EXPECT_NE(red->getMemoryRevision(), revision);
	EXPECT_EQ(known(far + int3(1, 0, 0)), std::vector{enemy->id});
	place(RED, {30, 30, 0});
	EXPECT_TRUE(known(far + int3(1, 0, 0)).empty());
}

TEST_F(RememberedMapTest, ARememberedTileStaysWhereItIsWhileItSaysTheSame)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto gold = findObjectAt(GOLD)->id;
	remove(gold);
	place(BLUE, {45, 50, 0});
	const auto * tile = red->getTile(GOLD); // A search kept between two commands holds such a tile.
	const auto revision = red->getMemoryRevision();
	place(BLUE, GOLD);
	EXPECT_EQ(red->getTile(GOLD), tile);
	EXPECT_EQ(known(GOLD), std::vector{gold});
	EXPECT_EQ(red->getMemoryRevision(), revision);
	place(BLUE, GOLD + int3(0, 4, 0));
	EXPECT_EQ(red->getTile(GOLD), tile);
	EXPECT_EQ(red->getMemoryRevision(), revision);
}

TEST_F(RememberedMapTest, TheGarrisonOfATownIsTheOneLastSeen)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * town = gameState()->players.at(BLUE).getTowns().front();
	const auto troops = [&](const CGObjectInstance * asked)
	{
		InfoAboutTown info;
		EXPECT_TRUE(red->getTownInfo(asked, info));
		return info.army.size();
	};
	const auto before = town->stacksCount();
	ASSERT_LT(before, GameConstants::ARMY_SIZE);
	const auto * remembered = red->getTown(town->id);
	EXPECT_NE(remembered, town) << "a town out of sight is never told live";

	InsertNewStack reinforcement;
	reinforcement.army = town->id;
	reinforcement.slot = town->getFreeSlot();
	reinforcement.type = CreatureID(0);
	reinforcement.count = 500;
	applyAndCheck(reinforcement, "reinforcement");
	EXPECT_EQ(red->getTown(town->id)->stacksCount(), before);
	EXPECT_EQ(dynamic_cast<const CGTownInstance *>(red->getObjInstance(town->id))->stacksCount(), before);
	EXPECT_EQ(troops(town), before) << "a live pointer from before tells nothing new";
	EXPECT_EQ(makeCallback(BLUE)->getTown(town->id), town);

	place(RED, town->visitablePos() + int3(0, 3, 0));
	EXPECT_EQ(red->getTown(town->id), town);
	EXPECT_EQ(troops(remembered), before + 1);
	EXPECT_EQ(remembered->stacksCount(), before) << "still safe to read";

	place(RED, {30, 30, 0});
	EXPECT_NE(red->getTown(town->id), town);
	EXPECT_EQ(red->getTown(town->id)->stacksCount(), before + 1);
}

TEST_F(RememberedMapTest, WhatAnotherDoesOutOfSightIsSecretButTheCalendarIsNot)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	const auto guards = [&](const CGObjectInstance * object) { return dynamic_cast<const CArmedInstance *>(object)->stacksCount(); };
	const auto guard = [&](int slot)
	{
		InsertNewStack pack;
		pack.army = mine;
		pack.slot = SlotID(slot);
		pack.type = CreatureID(0);
		pack.count = 5;
		applyAndCheck(pack, "guards of the mine");
	};
	const auto acting = std::exchange(gameState()->actingPlayers, {});
	guard(0);
	EXPECT_EQ(guards(red->getObj(mine)), 1) << "nobody did it";

	gameState()->actingPlayers = {BLUE};
	const auto revision = red->getMemoryRevision();
	guard(1);
	EXPECT_EQ(guards(red->getObj(mine)), 1);
	EXPECT_EQ(guards(gameState()->getObjInstance(mine)), 2);
	EXPECT_EQ(red->getMemoryRevision(), revision) << "the player notices nothing";
	setOwner(mine, BLUE);
	EXPECT_EQ(guards(red->getObj(mine)), 1) << "the older memory counts";
	EXPECT_EQ(red->getObj(mine)->getOwner(), PlayerColor::NEUTRAL);
	setOwner(mine, PlayerColor::NEUTRAL);
	EXPECT_EQ(guards(red->getObj(mine)), 1) << "looks as before, but is not";

	place(RED, MINE + int3(0, 2, 0));
	EXPECT_EQ(red->getObj(mine), gameState()->getObjInstance(mine));
	gameState()->actingPlayers = acting;
}

TEST_F(RememberedMapTest, TheCheckFindsASecretThatIsTold)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto * mine = dynamic_cast<CArmedInstance *>(gameState()->getObjInstance(findObjectAt(MINE)->id));
	ASSERT_NE(mine, nullptr);
	const auto turn = [&](bool change)
	{
		PlayerStartsTurn starts;
		starts.player = BLUE;
		gameState()->apply(starts);
		if(change)
			mine->setCreature(SlotID(0), CreatureID(0), 5); // no pack says so
		PlayerEndsTurn ends;
		ends.player = BLUE;
		gameState()->apply(ends);
		return gameState()->rememberedObjects.verify(*gameState(), "turn");
	};
	gameState()->actingPlayers.clear();
	EXPECT_EQ(turn(false), 0);
	EXPECT_GT(turn(true), 0);
}

TEST_F(RememberedMapTest, ASavedGameRemembersTheSame)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto mine = findObjectAt(MINE)->id;
	const auto gold = findObjectAt(GOLD)->id;
	const auto town = gameState()->players.at(BLUE).getTowns().front()->id;
	const auto troops = red->getTown(town)->stacksCount();
	setOwner(mine, BLUE);
	remove(gold);
	const auto wolves = spawn({50, 40, 0});
	InsertNewStack reinforcement;
	reinforcement.army = town;
	reinforcement.slot = gameState()->getTown(town)->getFreeSlot();
	reinforcement.type = CreatureID(0);
	reinforcement.count = 500;
	applyAndCheck(reinforcement, "reinforcement");
	const auto before = differences(RED);
	ASSERT_EQ(before.size(), 3);

	const auto saved = gameState()->saveToMemory();
	const auto load = [&](SightWatch::Stage next)
	{
		{
			Settings stored = settings.write["newHorizons"]["sightWatchStage"];
			stored->Integer() = static_cast<int>(next);
		}
		gameState()->loadFromMemory(saved);
		EXPECT_EQ(gameState()->rememberedObjects.verify(*gameState(), "load"), 0);
	};
	load(SightWatch::Stage::CONCEAL);
	ASSERT_EQ(differences(RED).size(), 3);
	EXPECT_EQ(remembered(mine).owner, PlayerColor::NEUTRAL);
	EXPECT_EQ(remembered(mine).anchor, before.at(mine)->anchor);
	EXPECT_EQ(red->getObj(mine)->getOwner(), PlayerColor::NEUTRAL);
	EXPECT_EQ(gameState()->getObjInstance(mine)->getOwner(), BLUE);
	EXPECT_EQ(known(GOLD), std::vector{gold});
	EXPECT_FALSE(lists(wolves));
	EXPECT_EQ(red->getTown(town)->stacksCount(), troops);
	EXPECT_EQ(gameState()->getTown(town)->stacksCount(), troops + 1);

	// The memory goes on as before the save.
	place(RED, MINE + int3(0, 2, 0));
	EXPECT_EQ(red->getObj(mine), gameState()->getObjInstance(mine));
	place(RED, GOLD + int3(0, 2, 0));
	EXPECT_TRUE(known(GOLD).empty());

	load(SightWatch::Stage::COUNT);
	EXPECT_EQ(differences(RED).size(), 3);
	EXPECT_TRUE(gameState()->rememberedObjects.standIns(gameState()->players.at(RED).team).empty());
	load(SightWatch::Stage::OFF);
	EXPECT_TRUE(differences(RED).empty());
}

TEST_F(RememberedMapTest, ARivalHeroIsRememberedWhereLastSeen)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const int3 meeting(40, 45, 0);
	const int3 lookout(40, 41, 0);
	const int3 far(60, 40, 0);
	const auto rival = findHeroByOwner(BLUE)->id;
	const auto sightings = [&]() -> const HeroSightings::Sightings & { return red->getHeroSightings(); };
	EXPECT_TRUE(sightings().empty()) << "never seen";
	place(RED, lookout);
	place(BLUE, meeting);
	EXPECT_TRUE(sightings().empty()) << "in sight";

	place(BLUE, far);
	EXPECT_EQ(red->getObj(rival, false), nullptr);
	ASSERT_EQ(sightings().size(), 1);
	const auto seen = sightings().at(rival);
	EXPECT_EQ(seen.place, meeting);
	EXPECT_EQ(seen.owner, BLUE);
	EXPECT_EQ(seen.hero, findHeroByOwner(BLUE)->getHeroTypeID());
	EXPECT_EQ(seen.day, gameState()->day);
	EXPECT_EQ(seen.army.size(), findHeroByOwner(BLUE)->stacksCount());
	EXPECT_GT(seen.getStrength(), 0);
	EXPECT_TRUE(makeCallback(BLUE)->getHeroSightings().empty());

	const auto revision = red->getSightingsRevision();
	place(BLUE, far + int3(1, 0, 0));
	EXPECT_EQ(red->getSightingsRevision(), revision) << "what happens out of sight is no news";
	const auto configure = [](SightWatch::Stage next)
	{
		Settings stored = settings.write["newHorizons"]["sightWatchStage"];
		stored->Integer() = static_cast<int>(next);
	};
	configure(SightWatch::Stage::CONCEAL); // The match itself has no Fog of War.
	gameState()->loadFromMemory(gameState()->saveToMemory());
	configure(SightWatch::Stage::OFF);
	ASSERT_EQ(sightings().size(), 1);
	EXPECT_EQ(sightings().at(rival).place, meeting);

	place(RED, {30, 30, 0});
	EXPECT_EQ(sightings().size(), 1);
	place(RED, lookout);
	EXPECT_TRUE(sightings().empty()) << "the place was seen empty";

	place(BLUE, meeting);
	place(RED, {30, 30, 0});
	ASSERT_EQ(sightings().size(), 1) << "the watcher left";
	place(BLUE, lookout);
	EXPECT_EQ(sightings().at(rival).place, meeting);
	gameState()->day += HeroSightings::LAST_DAYS;
	place(BLUE, far);
	EXPECT_EQ(sightings().size(), 1);
	gameState()->day += 1;
	place(BLUE, meeting);
	EXPECT_TRUE(sightings().empty()) << "too old";

	place(RED, lookout);
	place(BLUE, far);
	place(RED, {30, 30, 0});
	ASSERT_EQ(sightings().size(), 1);
	uncover({meeting}, ETileVisibility::HIDDEN);
	EXPECT_TRUE(sightings().empty()) << "the land is black again";

	place(RED, lookout);
	place(BLUE, meeting);
	place(BLUE, far);
	EXPECT_TRUE(sightings().empty()) << "the rival stood on black land";
	place(BLUE, meeting);
	uncover({meeting});
	place(BLUE, far);
	EXPECT_EQ(sightings().size(), 1) << "the land was uncovered below the rival";
}

TEST_F(RememberedMapTest, WithoutConcealmentEverybodyIsToldTheTruth)
{
	ASSERT_NO_FATAL_FAILURE(RememberedObjectsTest::begin());
	red = makeCallback(RED);
	const auto mine = findObjectAt(MINE)->id;
	const auto gold = findObjectAt(GOLD)->id;
	setOwner(mine, BLUE);
	remove(gold);
	EXPECT_EQ(red->getObj(mine)->getOwner(), BLUE);
	EXPECT_EQ(red->getObj(gold, false), nullptr);
	EXPECT_EQ(access(GOLD), EPathAccessibility::ACCESSIBLE);
}
