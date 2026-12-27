/*
 * SightWatchTest.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "../mock/TinyMapGameTest.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/StartInfo.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/campaign/CampaignHandler.h"
#include "../../lib/campaign/CampaignState.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../client/render/RememberedLandTone.h"

namespace
{
const PlayerColor SIGHT_RED(0);
const PlayerColor SIGHT_BLUE(1);
}

class SightWatchTest : public TinyMapGameTest
{
protected:
	void begin(SightWatch::Stage stage = SightWatch::Stage::COUNT)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(72, true)
			.playerActive(SIGHT_RED).playerActive(SIGHT_BLUE)
			.randomTown({12, 12, 0}, SIGHT_RED).randomTown({60, 60, 0}, SIGHT_BLUE)
			.hero({30, 30, 0}, HeroTypeID(0), SIGHT_RED).hero({40, 55, 0}, HeroTypeID(20), SIGHT_BLUE)
			.mine({50, 20, 0}, MapObjectSubID(0), SIGHT_RED);
		ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
		watch().start(*gameState(), stage);
		expectExactCounts("start");
	}

	SightWatch & watch() const { return gameState()->sightWatch; }
	TeamID team(PlayerColor player) const { return gameState()->players.at(player).team; }

	/// Counts every tile from the distance rule alone, then compares with a full rebuild.
	void expectExactCounts(const std::string & when)
	{
		for(const auto & [id, state] : gameState()->teams)
		{
			std::vector<const CGObjectInstance *> watching;
			for(const auto & player : gameState()->players)
				if(player.second.team == id)
					for(const auto * object : player.second.getOwnedObjects())
						watching.push_back(object);

			int wrong = 0;
			for(int z = 0; z < map()->levels(); ++z)
				for(int x = 0; x < map()->width; ++x)
					for(int y = 0; y < map()->height; ++y)
					{
						const int3 tile(x, y, z);
						const auto expected = std::ranges::count_if(watching, [&tile](const auto * object)
						{
							const auto center = object->getSightCenter();
							return center.z == tile.z && static_cast<int>(center.dist(tile, int3::DIST_2D)) <= SightWatch::watchRadius(*object);
						});
						wrong += watch().watchers(id, tile) != expected;
					}
			EXPECT_EQ(wrong, 0) << when << ", team " << id.getNum();
		}
		EXPECT_EQ(watch().rebuild(*gameState()), 0) << when;
	}

	void move(CGHeroInstance & hero, const int3 & anchor, TryMoveHero::EResult result)
	{
		TryMoveHero pack;
		pack.id = hero.id;
		pack.start = hero.anchorPos();
		pack.end = anchor;
		pack.movePoints = hero.movementPointsRemaining();
		pack.result = result;
		gameState()->apply(pack);
		ASSERT_EQ(hero.anchorPos(), anchor);
	}

	void setOwner(const CGObjectInstance & object, PlayerColor owner)
	{
		SetObjectProperty pack;
		pack.id = object.id;
		pack.what = ObjProperty::OWNER;
		pack.identifier = ObjPropertyID(owner);
		gameState()->apply(pack);
	}
};

TEST_F(SightWatchTest, StepsAndTeleportsFollowTheHero)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto * hero = findHeroByOwner(SIGHT_RED);
	const auto start = hero->anchorPos();
	int step = 0;
	for(const int3 & way : {int3(1, 0, 0), int3(1, 1, 0), int3(0, 1, 0), int3(-1, 1, 0), int3(-1, -1, 0)})
	{
		ASSERT_NO_FATAL_FAILURE(move(*hero, hero->anchorPos() + way, TryMoveHero::SUCCESS));
		expectExactCounts("step " + std::to_string(++step));
	}

	ASSERT_NO_FATAL_FAILURE(move(*hero, {3, 70, 0}, TryMoveHero::TELEPORTATION));
	expectExactCounts("teleport to the map edge");
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), start), 0);

	ASSERT_NO_FATAL_FAILURE(move(*hero, {30, 30, 1}, TryMoveHero::TELEPORTATION));
	expectExactCounts("teleport underground");
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), hero->visitablePos()), 1);
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), int3(hero->visitablePos().x, hero->visitablePos().y, 0)), 0);
}

TEST_F(SightWatchTest, OwnersAndRemovalFollow)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * mine = findObjectAt({50, 20, 0});
	ASSERT_NE(mine, nullptr);
	const auto place = mine->visitablePos();
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), place), 1);

	setOwner(*mine, SIGHT_BLUE);
	expectExactCounts("captured mine");
	EXPECT_EQ(watch().watchers(team(SIGHT_RED), place), 0);
	EXPECT_EQ(watch().watchers(team(SIGHT_BLUE), place), 1);

	setOwner(*mine, PlayerColor::NEUTRAL);
	expectExactCounts("abandoned mine");
	EXPECT_EQ(watch().watchers(team(SIGHT_BLUE), place), 0);

	RemoveObject pack(findHeroByOwner(SIGHT_RED)->id, SIGHT_BLUE);
	gameState()->apply(pack);
	expectExactCounts("beaten hero");
}

TEST_F(SightWatchTest, SightBonusesFollow)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * hero = findHeroByOwner(SIGHT_RED);
	const int before = hero->getSightRadius();
	for(const int change : {4, -6})
	{
		GiveBonus pack(GiveBonus::ETarget::OBJECT);
		pack.id = hero->id;
		pack.bonus = Bonus(BonusDuration::ONE_DAY, BonusType::SIGHT_RADIUS, BonusSource::OTHER, change, BonusSourceID());
		gameState()->apply(pack);
		expectExactCounts("sight bonus " + std::to_string(change));
	}
	EXPECT_NE(hero->getSightRadius(), before);

	NewTurn day;
	day.day = gameState()->day + 1;
	gameState()->apply(day);
	EXPECT_EQ(hero->getSightRadius(), before);
	expectExactCounts("the bonuses ran out");
}

TEST_F(SightWatchTest, TownsWatchFurtherWithBetterWalls)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto * town = gameState()->players.at(SIGHT_RED).getTowns().front();
	const auto rebuildAs = [&](std::set<BuildingID> walls)
	{
		RazeStructures raze;
		raze.tid = town->id;
		for(const auto wall : {BuildingID::FORT, BuildingID::CITADEL, BuildingID::CASTLE})
			if(town->hasBuilt(wall))
				raze.bid.insert(wall);
		gameState()->apply(raze);
		NewStructures build;
		build.tid = town->id;
		build.bid = std::move(walls);
		gameState()->apply(build);
		expectExactCounts("walls");
		return SightWatch::watchRadius(*town);
	};
	const int village = rebuildAs({});
	const int fort = rebuildAs({BuildingID::FORT});
	const int citadel = rebuildAs({BuildingID::FORT, BuildingID::CITADEL});
	const int castle = rebuildAs({BuildingID::FORT, BuildingID::CITADEL, BuildingID::CASTLE});
	EXPECT_LT(town->getSightRadius(), village);
	EXPECT_LT(village, fort);
	EXPECT_LT(fort, citadel);
	EXPECT_LT(citadel, castle);
}

TEST_F(SightWatchTest, OnlyExploredLandIsSeen)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto red = team(SIGHT_RED);
	const int3 distant = gameState()->players.at(SIGHT_RED).getTowns().front()->visitablePos() + int3(6, 0, 0);
	ASSERT_GT(watch().watchers(red, distant), 0);
	EXPECT_FALSE(watch().isSeenNow(*gameState(), red, distant));
	revealMap(SIGHT_RED);
	EXPECT_TRUE(watch().isSeenNow(*gameState(), red, distant));
	EXPECT_FALSE(watch().isSeenNow(*gameState(), red, {30, 30, 1}));
	EXPECT_FALSE(watch().isSeenNow(*gameState(), red, {-1, 0, 0}));

	watch().start(*gameState(), SightWatch::Stage::OFF);
	EXPECT_TRUE(watch().isSeenNow(*gameState(), red, {30, 30, 1})) << "without the watch explored land is seen";
}

TEST_F(SightWatchTest, AlliesShareTheirSight)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto red = team(SIGHT_RED);
	gameState()->teams.at(team(SIGHT_BLUE)).players.clear();
	gameState()->teams.at(red).players.insert(SIGHT_BLUE);
	gameState()->players.at(SIGHT_BLUE).team = red;
	watch().start(*gameState(), SightWatch::Stage::CONCEAL);
	expectExactCounts("alliance");

	auto * ally = findHeroByOwner(SIGHT_BLUE);
	ASSERT_NO_FATAL_FAILURE(move(*ally, findHeroByOwner(SIGHT_RED)->anchorPos() + int3(1, 0, 0), TryMoveHero::TELEPORTATION));
	expectExactCounts("allied heroes side by side");
	EXPECT_EQ(watch().watchers(red, ally->visitablePos()), 2);
	revealMap(SIGHT_RED);
	EXPECT_TRUE(makeCallback(SIGHT_RED)->isVisible(ally));
}

TEST_F(SightWatchTest, OnlyTheLastStageHidesAHeroOutOfSight)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	revealMap(SIGHT_RED);
	const auto red = makeCallback(SIGHT_RED);
	const auto blue = makeCallback(SIGHT_BLUE);
	auto * enemy = findHeroByOwner(SIGHT_BLUE);
	const auto listed = [&]() { return vstd::contains(red->getAllVisitableObjs(), static_cast<const CGObjectInstance *>(enemy)); };
	EXPECT_TRUE(listed());

	watch().start(*gameState(), SightWatch::Stage::CONCEAL);
	EXPECT_FALSE(listed());
	EXPECT_EQ(red->getObj(enemy->id, false), nullptr);
	EXPECT_TRUE(red->getVisitableObjs(enemy->visitablePos()).empty());
	EXPECT_TRUE(red->getBlockingObjs(enemy->visitablePos()).empty());
	EXPECT_TRUE(red->getFlaggableObjects(enemy->visitablePos()).empty());
	EXPECT_TRUE(red->getHeroes(SIGHT_BLUE).empty());
	EXPECT_TRUE(blue->isVisible(enemy));
	EXPECT_NE(red->getObj(gameState()->players.at(SIGHT_BLUE).getTowns().front()->id, false), nullptr) << "towns stay known";

	ASSERT_NO_FATAL_FAILURE(move(*enemy, findHeroByOwner(SIGHT_RED)->anchorPos() + int3(4, 0, 0), TryMoveHero::TELEPORTATION));
	EXPECT_TRUE(listed());
	EXPECT_NE(red->getObj(enemy->id, false), nullptr);
}

TEST_F(SightWatchTest, AMissedChangeIsFoundAndRepaired)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	// Moves the mine without a pack, which is what a forgotten hook looks like.
	findObjectAt({50, 20, 0})->setAnchorPos({55, 25, 0});
	EXPECT_GT(watch().rebuild(*gameState()), 0);
	EXPECT_EQ(watch().rebuild(*gameState()), 0);
}

TEST_F(SightWatchTest, ALoadedGameBuildsTheCountsAgain)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto red = team(SIGHT_RED);
	const auto place = findHeroByOwner(SIGHT_RED)->visitablePos();
	const auto setStage = [](int stage)
	{
		Settings stored = settings.write["newHorizons"]["sightWatchStage"];
		stored->Integer() = stage;
	};
	setStage(1);
	EXPECT_EQ(SightWatch::configuredStage(false), SightWatch::Stage::COUNT);
	const auto saved = gameState()->saveToMemory();
	watch().start(*gameState(), SightWatch::Stage::OFF);
	EXPECT_TRUE(saved == gameState()->saveToMemory()) << "the counts are not saved";
	EXPECT_EQ(watch().watchers(red, place), 0);
	gameState()->loadFromMemory(saved);
	EXPECT_EQ(watch().watchers(red, place), 1);
	EXPECT_EQ(watch().rebuild(*gameState()), 0);
	setStage(0);
	gameState()->loadFromMemory(saved);
	EXPECT_FALSE(watch().active());
}

TEST_F(SightWatchTest, AHeroWatchesLessThanTheFurthestLandItUncovers)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * hero = findHeroByOwner(SIGHT_RED);
	GiveBonus pack(GiveBonus::ETarget::OBJECT);
	pack.id = hero->id;
	pack.bonus = Bonus(BonusDuration::ONE_WEEK, BonusType::SIGHT_RADIUS, BonusSource::OTHER, 15, BonusSourceID());
	gameState()->apply(pack);
	EXPECT_GT(hero->getSightRadius(), 13);
	EXPECT_EQ(SightWatch::watchRadius(*hero), 13);
	expectExactCounts("far-sighted hero");
}

TEST_F(SightWatchTest, DarkLandIsSeenOnlyFromCloseBy)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	revealMap(SIGHT_RED);
	revealMap(SIGHT_BLUE);
	const auto red = team(SIGHT_RED);
	const auto blue = team(SIGHT_BLUE);
	auto * hero = findHeroByOwner(SIGHT_RED);
	const auto here = hero->visitablePos();
	const auto seen = [&](const int3 & tile) { return watch().isSeenNow(*gameState(), red, tile); };
	ASSERT_TRUE(seen(here + int3(4, 0, 0)));

	watch().darkenUntil({blue, here, 20}, 7);
	EXPECT_EQ(watch().rebuild(*gameState()), 0);
	EXPECT_TRUE(watch().isDark(red, here));
	EXPECT_FALSE(watch().isDark(blue, here)) << "the spared team";
	EXPECT_FALSE(watch().isDark(red, here + int3(0, 0, 1))) << "another level";
	EXPECT_TRUE(seen(here + int3(2, 0, 0)));
	EXPECT_FALSE(seen(here + int3(3, 0, 0)));
	EXPECT_EQ(watch().nearWatchers(red, here + int3(3, 0, 0)), 0);
	EXPECT_GT(watch().watchers(red, here + int3(3, 0, 0)), 0);

	ASSERT_NO_FATAL_FAILURE(move(*hero, hero->anchorPos() + int3(1, 0, 0), TryMoveHero::SUCCESS));
	expectExactCounts("a step in the dark");
	EXPECT_TRUE(seen(here + int3(3, 0, 0)));

	// A second area over the same land keeps it dark after the first one ends.
	watch().darkenUntil({blue, here + int3(5, 0, 0), 10}, 14);
	const auto beginDay = [&](int day)
	{
		NewTurn pack;
		pack.day = day;
		gameState()->apply(pack);
		expectExactCounts("day " + std::to_string(day));
	};
	beginDay(7);
	EXPECT_TRUE(watch().isDark(red, here + int3(-10, 0, 0)));
	beginDay(8);
	EXPECT_FALSE(watch().isDark(red, here + int3(-10, 0, 0)));
	EXPECT_TRUE(watch().isDark(red, here));
	beginDay(15);
	EXPECT_FALSE(watch().isDark(red, here));
	EXPECT_TRUE(seen(here + int3(4, 0, 0)));
}

TEST_F(SightWatchTest, ATimedWatchLastsUntilItsLastDay)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	revealMap(SIGHT_RED);
	const auto red = team(SIGHT_RED);
	const int3 place(50, 45, 0);
	const auto seen = [&]() { return watch().isSeenNow(*gameState(), red, place + int3(9, 0, 0)); };
	const auto beginDay = [&](int day)
	{
		NewTurn pack;
		pack.day = day;
		gameState()->apply(pack);
		EXPECT_EQ(watch().rebuild(*gameState()), 0) << "day " << day;
	};
	ASSERT_FALSE(seen());
	watch().watchUntil({red, place, 9}, 3);
	watch().watchUntil({red, place, 9}, 7);
	watch().watchUntil({red, place, 9}, 5);
	EXPECT_EQ(watch().watchers(red, place), 1) << "a repeated visit prolongs the watch";
	EXPECT_EQ(watch().rebuild(*gameState()), 0);
	EXPECT_TRUE(seen());
	EXPECT_EQ(watch().watchers(team(SIGHT_BLUE), place + int3(9, 0, 0)), 0);
	beginDay(7);
	EXPECT_TRUE(seen());
	beginDay(8);
	EXPECT_FALSE(seen());
}

TEST_F(SightWatchTest, OneLookAnswersForEveryTile)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const CCallback red(gameState(), SIGHT_RED, nullptr);
	watch().start(*gameState(), SightWatch::Stage::CONCEAL);
	auto * hero = findHeroByOwner(SIGHT_RED);
	ASSERT_NO_FATAL_FAILURE(move(*hero, {3, 70, 0}, TryMoveHero::TELEPORTATION));

	const auto sight = red.getTeamSight();
	const int3 size = red.getMapSize();
	int seen = 0;
	int remembered = 0;
	// one tile more on each side, as the edge of the view asks for them
	for(int z = -1; z <= size.z; ++z)
		for(int x = -1; x <= size.x; ++x)
			for(int y = -1; y <= size.y; ++y)
			{
				const int3 tile(x, y, z);
				ASSERT_EQ(sight.isSeenNow(tile), red.isSeenNow(tile)) << tile.toString();
				ASSERT_EQ(sight.isRemembered(tile), red.isInTheMap(tile) && red.isVisible(tile) && !red.isSeenNow(tile)) << tile.toString();
				seen += sight.isSeenNow(tile);
				remembered += sight.isRemembered(tile);
			}
	EXPECT_GT(seen, 0);
	EXPECT_GT(remembered, 0);
	EXPECT_FALSE(watch().sightOf(*gameState(), TeamID::NO_TEAM).isSeenNow(hero->visitablePos()));
}

TEST_F(SightWatchTest, OnlyTheWholeRuleShowsRememberedLand)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const CCallback red(gameState(), SIGHT_RED, nullptr);
	EXPECT_FALSE(red.distinguishesRememberedLand());

	auto * hero = findHeroByOwner(SIGHT_RED);
	const auto start = hero->visitablePos();
	ASSERT_NO_FATAL_FAILURE(move(*hero, {3, 70, 0}, TryMoveHero::TELEPORTATION));
	EXPECT_TRUE(red.isSeenNow(start));

	watch().start(*gameState(), SightWatch::Stage::CONCEAL);
	EXPECT_TRUE(red.distinguishesRememberedLand());
	EXPECT_TRUE(red.isVisible(start)) << "explored land is never forgotten";
	EXPECT_FALSE(red.isSeenNow(start));
	EXPECT_FALSE(red.isSeenNow({70, 2, 0})) << "never explored";
	EXPECT_FALSE(red.isSeenNow({-1, 5, 0}));

	const auto revision = red.getSightRevision();
	ASSERT_NO_FATAL_FAILURE(move(*hero, start, TryMoveHero::TELEPORTATION));
	EXPECT_NE(red.getSightRevision(), revision);
	EXPECT_TRUE(red.isSeenNow(start));
}

TEST(SightWatchSetting, IsOffByDefault)
{
	EXPECT_EQ(SightWatch::configuredStage(false), SightWatch::Stage::OFF);
	EXPECT_EQ(SightWatch::configuredStage(true), SightWatch::Stage::CONCEAL);
}

/// Parameter: the new-game Fog of War request (absent, on or off).
class FogOfWarRuleTest : public SightWatchTest, public ::testing::WithParamInterface<std::optional<bool>>
{
protected:
	bool expectedOn() const { return GetParam().value_or(ExtraOptionsInfo::FOG_OF_WAR_DEFAULT); }

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.fogOfWar = GetParam();
	}
};

TEST_P(FogOfWarRuleTest, SurvivesSaveAndLoadAndIgnoresTheLobby)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(SIGHT_RED).playerActive(SIGHT_BLUE)
		.hero({8, 8, 0}, HeroTypeID(0), SIGHT_RED).hero({30, 30, 0}, HeroTypeID(20), SIGHT_BLUE);
	ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
	EXPECT_EQ(gameState()->fogOfWarEnabled, expectedOn());
	EXPECT_EQ(watch().conceals(), expectedOn());
	EXPECT_EQ(CCallback(gameState(), SIGHT_RED, nullptr).isFogOfWarEnabled(), expectedOn());

	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	EXPECT_EQ(loaded.fogOfWarEnabled, expectedOn());
	EXPECT_EQ(loaded.sightWatch.conceals(), expectedOn());
	StartInfo incoming = *loaded.getStartInfo();
	incoming.mode = EStartMode::LOAD_GAME;
	incoming.extraOptionsInfo.fogOfWar = !expectedOn();
	loaded.updateOnLoad(incoming);
	EXPECT_EQ(loaded.fogOfWarEnabled, expectedOn()) << "a lobby choice never changes a saved match";
	EXPECT_EQ(loaded.getStartInfo()->extraOptionsInfo.fogOfWar, GetParam());
}

INSTANTIATE_TEST_SUITE_P(AllRequests, FogOfWarRuleTest, ::testing::Values(std::nullopt, true, false),
	[](const auto & info) { return std::string(info.param ? (*info.param ? "on" : "off") : "absent"); });

class FogOfWarCampaignTest : public ::testing::TestWithParam<std::optional<bool>>
{
public:
	static void SetUpTestSuite() { VCMI_TEST_REQUIRE_ORIGINAL_DATA(); }

protected:
	std::shared_ptr<CampaignState> campaign;

	void play(CampaignScenarioID scenario)
	{
		campaign->setCurrentMap(scenario);
		campaign->setCurrentMapBonus(0);
		StartInfo info;
		info.mode = EStartMode::CAMPAIGN;
		info.campState = campaign;
		info.extraOptionsInfo.fogOfWar = GetParam();
		const auto header = campaign->getMapHeader(scenario);
		ASSERT_TRUE(header);
		for(size_t index = 0; index < header->players.size(); ++index)
		{
			const auto & player = header->players[index];
			if(!player.canHumanPlay && !player.canComputerPlay)
				continue;
			auto & settings = info.playerInfos[PlayerColor(index)];
			settings.color = PlayerColor(index);
			settings.castle = player.defaultCastle();
			settings.hero = player.defaultHero();
			if(player.canHumanPlay)
				settings.connectedPlayerIDs.insert(PlayerConnectionID(1));
		}

		CGameState game;
		game.preInit(LIBRARY);
		GameRandomizer randomizer(game);
		Load::ProgressAccumulator progress;
		game.init(nullptr, &info, randomizer, progress, false);
		EXPECT_FALSE(game.players.empty());
		EXPECT_EQ(game.fogOfWarEnabled, GetParam().value_or(false));
		EXPECT_EQ(game.sightWatch.conceals(), GetParam().value_or(false));
	}
};

TEST_P(FogOfWarCampaignTest, EveryScenarioStartsWithItOnlyWhenAsked)
{
	campaign = CampaignHandler::getCampaign("DATA/GOOD1");
	ASSERT_TRUE(campaign);
	const auto next = [this]()
	{
		const auto scenarios = campaign->allScenarios();
		const auto found = std::ranges::find_if(scenarios, [this](auto id) { return campaign->isAvailable(id); });
		return found == scenarios.end() ? CampaignScenarioID::NONE : *found;
	};
	const auto first = next();
	ASSERT_NE(first, CampaignScenarioID::NONE);
	ASSERT_NO_FATAL_FAILURE(play(first));

	campaign->setCurrentMapAsConquered({});
	const auto second = next();
	ASSERT_NE(second, CampaignScenarioID::NONE);
	ASSERT_NE(second, first);
	ASSERT_NO_FATAL_FAILURE(play(second));
}

INSTANTIATE_TEST_SUITE_P(AllRequests, FogOfWarCampaignTest, ::testing::Values(std::nullopt, true, false),
	[](const auto & info) { return std::string(info.param ? (*info.param ? "on" : "off") : "absent"); });

TEST(FogOfWarRuleSerialization, OlderFormatsHaveNoRequestAndRefuseOne)
{
	for(const auto request : {std::optional<bool>{}, std::optional(true), std::optional(false)})
	{
		ExtraOptionsInfo source;
		source.fogOfWar = request;
		CMemorySerializer wire;
		source.serialize(wire.oser);
		ExtraOptionsInfo target;
		target.serialize(wire.iser);
		EXPECT_EQ(target.fogOfWar, request);

		CMemorySerializer older;
		older.oser.version = ESerializationVersion::NEW_HORIZONS_ITEM_EFFECTS;
		older.iser.version = ESerializationVersion::NEW_HORIZONS_ITEM_EFFECTS;
		if(request.value_or(false))
		{
			EXPECT_THROW(source.serialize(older.oser), std::runtime_error);
			continue;
		}
		source.serialize(older.oser);
		target.fogOfWar = true;
		target.serialize(older.iser);
		EXPECT_FALSE(target.fogOfWar);
	}
}

TEST(RememberedLandTone, LosesMostColourAndAboutFortyPercentOfTheBrightness)
{
	const ColorRGBA white(255, 255, 255);
	const auto toned = rememberedLandTone::apply(white);
	EXPECT_EQ(toned, ColorRGBA(142, 150, 168));
	EXPECT_EQ(rememberedLandTone::apply(white, 0), white);
	EXPECT_EQ(rememberedLandTone::apply(ColorRGBA(0, 0, 0)), ColorRGBA(0, 0, 0));

	const ColorRGBA grass(40, 120, 20);
	const auto old = rememberedLandTone::apply(grass);
	EXPECT_LT(old.g - old.r, (grass.g - grass.r) / 3);
	const auto half = rememberedLandTone::apply(grass, 128);
	EXPECT_LT(old.g, half.g);
	EXPECT_LT(half.g, grass.g);
	EXPECT_EQ(rememberedLandTone::apply(ColorRGBA(9, 9, 9, 77)).a, 77);
}
