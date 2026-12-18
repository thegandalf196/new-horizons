/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/battle/engagement/EngagementPath.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"

/// What the attacker meets on its way to the attack hex: Overwatch shots and obstacles, and a
/// Skirmisher's move before its volley; the forecast's description against the server.
class EngagementPathTest : public engagementTest::EngagementForecastFixture
{
protected:
	static constexpr int32_t obstacleId = 7001;

	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		// Overwatch belongs to the current Order rules.
		const JsonNode file(JsonPath::builtin("config/newHorizonsCombat"));
		loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, file["combat"]["heroCommands"]);
	}

	/// A defender's spell obstacle on `hex`.
	void place(SpellID spell, const std::string & trigger, BattleHex hex, bool trap = false, bool hidden = false)
	{
		SpellCreatedObstacle obstacle;
		obstacle.uniqueID = obstacleId;
		obstacle.ID = spell;
		obstacle.trigger = trigger.empty() ? SpellID(SpellID::NONE) : SpellID(SpellID::decode(trigger));
		obstacle.pos = hex;
		obstacle.casterSide = BattleSide::DEFENDER;
		obstacle.turnsRemaining = 3;
		obstacle.spellLevel = 1;
		obstacle.casterSpellPower = 1;
		obstacle.casterPowerDivisor = 1;
		obstacle.minimalDamage = 60;
		obstacle.damageSnapshot = true;
		obstacle.passable = true;
		obstacle.trap = trap;
		obstacle.hidden = hidden;
		obstacle.removeOnTrigger = hidden;
		obstacle.customSize.insert(hex);
		BattleObstaclesChanged packet;
		packet.battleID = BattleID(0);
		packet.change = ObstacleChanges(obstacleId, BattleChanges::EOperation::ADD);
		obstacle.toInfo(packet.change);
		gameHandler->sendAndApply(packet);
	}

	void clear()
	{
		if(!battle()->battleGetObstacleByID(obstacleId))
			return;
		BattleObstaclesChanged packet;
		packet.battleID = BattleID(0);
		packet.change = ObstacleChanges(obstacleId, BattleChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(packet);
	}

	/// `name` walks from (5, 5) to (9, 5) and strikes a Swordsman stack at (10, 5); `prepare` sets the way.
	void walkInto(const char * name, int attackers, const std::function<void()> & prepare, size_t hazards, size_t shots)
	{
		for(int seedValue = 1; seedValue <= 6; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << name << " " << attackers << " seed " << seedValue);
			prepare();
			auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(name), BattleHex(5, 5), attackers);
			auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 5), 20);
			ASSERT_TRUE(attacker && defender);
			calm(attacker, defender);
			const BattleHex from(9, 5);
			const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
			const battle::engagement::Leg leg{from, distance, attacker->hasBonusOfType(BonusType::FLYING) ? distance : 0};
			const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, leg);
			EXPECT_EQ(description.leg.hazards.size(), hazards);
			EXPECT_EQ(std::ranges::count(description.blows, battle::engagement::BlowRole::OVERWATCH, &battle::engagement::Blow::role),
				static_cast<std::ptrdiff_t>(shots));
			ASSERT_NO_FATAL_FAILURE(verify(description, attacker, defender, seedValue, [&]
			{
				battle()->activeStack = attacker->unitId();
				return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(attacker->unitSide()),
					BattleAction::makeMeleeAttack(attacker, defender->getPosition(), from));
			}));
			clear();
		}
	}
};

TEST_F(EngagementPathTest, ObstaclesOnTheWayStrikeOrStopTheAttacker)
{
	startGame();
	startBattle();
	beginCombat();
	const auto fireWall = [this] { place(SpellID::FIRE_WALL, "core:fireWallTrigger", BattleHex(6, 5)); };
	walkInto("core:swordsman", 10, fireWall, 1, 0);
	walkInto("core:swordsman", 1, fireWall, 1, 0);
	const auto landMine = [this] { place(SpellID::LAND_MINE, "core:landMineTrigger", BattleHex(7, 5), false, true); };
	// A hidden mine goes off, and hidden Quicksand holds the walker so that no blow follows, only
	// under a side that does not see them. A side with a stack native to the battlefield sees
	// them: it walks around the Quicksand and over the mine unharmed.
	landMine();
	const auto mine = battle()->battleGetObstacleByID(obstacleId);
	ASSERT_TRUE(mine);
	const bool seen = battle()->battleIsObstacleVisibleForSide(*mine, BattleSide::ATTACKER);
	clear();
	{
		SCOPED_TRACE(seen ? "the attackers see hidden obstacles" : "the attackers do not see hidden obstacles");
		walkInto("core:pikeman", 10, landMine, seen ? 0 : 1, 0);
		walkInto("core:swordsman", 10, [this] { place(SpellID::QUICKSAND, "", BattleHex(6, 5), true, true); }, seen ? 0 : 1, 0);
	}
	// A flyer passes over them all and meets only what lies where it lands.
	walkInto("core:griffin", 10, fireWall, 0, 0);
}

TEST_F(EngagementPathTest, OverwatchShootsTheAttackerOnItsWay)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"overwatch"}));
	startBattle();
	beginCombat();
	CStack * shooter = nullptr;
	const auto ready = [&]
	{
		if(!shooter)
		{
			shooter = addStack(BattleSide::DEFENDER, creatureByName("core:archer"), BattleHex(14, 2), 20);
			grant(shooter, BonusType::NO_LUCK);
			grant(shooter, BonusType::NO_MORALE);
		}
		spend(shooter, [this](battle::CUnitState & state)
		{
			state.battlecraftOverwatchReadyRound = battle()->getRound();
			state.battlecraftOverwatchUsedRound = -1;
			state.shots.reset();
		});
		ASSERT_TRUE(battle()->battleOverwatchReady(shooter));
	};
	alsoStruck.clear();
	walkInto("core:swordsman", 10, ready, 0, 1);
	walkInto("core:swordsman", 1, ready, 0, 1);
}

TEST_F(EngagementPathTest, SkirmisherMovesThenShootsAtItsReducedDamage)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"skirmisher"}));
	startBattle();
	beginCombat();
	aiPrices = false;
	for(const auto mark : {Mark::PLAIN, Mark::SHOOTS_BACK, Mark::SHOOTS_FIRST})
		for(int seedValue = 1; seedValue <= 6; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << "mark " << static_cast<int>(mark) << " seed " << seedValue);
			auto [shooter, target] = deployVolley(Shooter::DOUBLE, mark, 10, 10);
			ASSERT_TRUE(shooter && target);
			const BattleHex from(4, 5);
			ASSERT_TRUE(battle()->battleCanSkirmisherAttackFromHex(shooter, target->getPosition(), from));
			const int distance = static_cast<int>(battle()->battleGetDistances(shooter, shooter->getPosition())[from.toInt()]);
			const auto description = battle::engagement::skirmishEngagement(*battle(), *shooter, *target, {from, distance});
			ASSERT_NO_FATAL_FAILURE(verify(description, shooter, target, seedValue, [&]
			{
				battle()->activeStack = shooter->unitId();
				auto action = BattleAction::makeMeleeAttack(shooter, target->getPosition(), from, false);
				action.archerySkirmisherAttack = true;
				return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(shooter->unitSide()), action);
			}));
		}
}

TEST_F(EngagementPathTest, AForecastDoesNotReadAMineItsSideCannotSee)
{
	startGame();
	startBattle();
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(5, 5), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 5), 20);
	ASSERT_TRUE(attacker && defender);
	place(SpellID::LAND_MINE, "core:landMineTrigger", BattleHex(7, 5), false, true);
	const auto mine = battle()->battleGetObstacleByID(obstacleId);
	ASSERT_TRUE(mine);
	// A battlefield none of the attacking side is native to, so that side does not see the mine.
	for(const auto terrain : {ETerrainId::DIRT, ETerrainId::SAND, ETerrainId::GRASS, ETerrainId::SNOW, ETerrainId::SWAMP,
		ETerrainId::ROUGH, ETerrainId::SUBTERRANEAN, ETerrainId::LAVA})
	{
		battle()->terrainType = terrain;
		if(!battle()->battleIsObstacleVisibleForSide(*mine, BattleSide::ATTACKER))
			break;
	}
	ASSERT_FALSE(battle()->battleIsObstacleVisibleForSide(*mine, BattleSide::ATTACKER));
	beginCombat();
	calm(attacker, defender);
	const BattleHex from(9, 5);
	const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
	const battle::engagement::Leg leg{from, distance, 0};
	// The battle itself knows the mine lies on the way.
	const auto known = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, leg);
	EXPECT_EQ(known.leg.hazards.size(), 1u);
	// The attacking player's forecast is built without it: the owner's ruling lets a forecast read
	// the enemy hero's perks, not a hidden mine. The fight may then fall outside the range shown.
	const CPlayerBattleCallback view(battle(), battle()->sideToPlayer(BattleSide::ATTACKER));
	const auto seen = battle::engagement::meleeEngagement(view, *attacker, *defender, leg);
	EXPECT_TRUE(seen.leg.hazards.empty());
	EXPECT_TRUE(seen.leg.path.empty());
	battle()->activeStack = attacker->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(BattleSide::ATTACKER),
		BattleAction::makeMeleeAttack(attacker, defender->getPosition(), from)));
	EXPECT_FALSE(battle()->battleGetObstacleByID(obstacleId)) << "the mine went off under the attacker";
}

TEST_F(EngagementPathTest, ASkirmishersTargetAnswersInTheRulesOrder)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"skirmisher"}));
	startBattle();
	beginCombat();
	// Written from the rules: the target shoots back after the first shot, or before it with
	// First Strike, and the Skirmisher fires its two shots.
	for(const auto mark : {Mark::PLAIN, Mark::SHOOTS_BACK, Mark::SHOOTS_FIRST})
	{
		SCOPED_TRACE(testing::Message() << "mark " << static_cast<int>(mark));
		auto [shooter, target] = deployVolley(Shooter::DOUBLE, mark, 100, 300);
		ASSERT_TRUE(shooter && target);
		const auto a = shooter->unitId();
		const auto d = target->unitId();
		const BattleHex from(4, 5);
		server.attacks.clear();
		battle()->activeStack = a;
		auto action = BattleAction::makeMeleeAttack(shooter, target->getPosition(), from, false);
		action.archerySkirmisherAttack = true;
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(shooter->unitSide()), action));
		std::vector<engagementTest::StruckBlow> struck;
		for(const auto & made : server.attacks)
			for(const auto & hit : made.bsa)
				struck.push_back({made.stackAttacking, hit.stackAttacked, made.counter()});
		const std::vector<engagementTest::StruckBlow> expected = mark == Mark::PLAIN ? std::vector<engagementTest::StruckBlow>{{a, d, false}, {a, d, false}}
			: mark == Mark::SHOOTS_BACK ? std::vector<engagementTest::StruckBlow>{{a, d, false}, {d, a, true}, {a, d, false}}
			: std::vector<engagementTest::StruckBlow>{{d, a, true}, {a, d, false}, {a, d, false}};
		EXPECT_EQ(struck, expected);
		remove(shooter, target);
	}
}

TEST_F(EngagementPathTest, AOneHexStepOfATwoHexUnitAndAStrikeAndReturnPastAnObstacle)
{
	startGame();
	startBattle();
	beginCombat();
	namespace engagement = battle::engagement;
	const auto cause = [this](const char * name, BattleHex start, BattleHex at, BattleHex from)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(name), start, 10);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), at, 10);
		EXPECT_TRUE(attacker && defender);
		if(!attacker || !defender)
			return std::string("no stacks");
		const int distance = static_cast<int>(battle()->battleGetDistances(attacker, start)[from.toInt()]);
		const engagement::Leg leg{from, distance, attacker->hasBonusOfType(BonusType::FLYING) ? distance : 0};
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, leg);
		remove(attacker, defender);
		return description.unsupported;
	};
	// The paths are followed only when something on the field can meet them: a Fire Wall away from both.
	EXPECT_EQ(cause("core:cavalier", BattleHex(5, 5), BattleHex(8, 5), BattleHex(6, 5)), "");
	EXPECT_EQ(cause("core:harpy", BattleHex(5, 5), BattleHex(10, 5), BattleHex(9, 5)), "");
	place(SpellID::FIRE_WALL, "core:fireWallTrigger", BattleHex(12, 9));
	EXPECT_EQ(cause("core:cavalier", BattleHex(5, 5), BattleHex(8, 5), BattleHex(6, 5)), "a one-hex step of a two-hex unit");
	EXPECT_EQ(cause("core:harpy", BattleHex(5, 5), BattleHex(10, 5), BattleHex(9, 5)),
		"strike and return past an Overwatch shot or an obstacle");
	clear();
}

TEST_F(EngagementPathTest, AnOverwatchShotThatStrikesFurtherUnits)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"overwatch"}));
	startBattle();
	beginCombat();
	auto * shooter = addStack(BattleSide::DEFENDER, creatureByName("core:magog"), BattleHex(14, 2), 20);
	ASSERT_TRUE(shooter);
	spend(shooter, [this](battle::CUnitState & state)
	{
		state.battlecraftOverwatchReadyRound = battle()->getRound();
		state.battlecraftOverwatchUsedRound = -1;
	});
	ASSERT_TRUE(battle()->battleOverwatchReady(shooter));
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 5), 20);
	ASSERT_TRUE(attacker && defender);
	const BattleHex from(9, 5);
	const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
	EXPECT_EQ(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {from, distance}).unsupported,
		"an Overwatch shot that strikes further units");
	remove(attacker, defender);
}

TEST_F(EngagementPathTest, AShroudPathThroughOtherUnits)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "shroudOfMalassa", {"veiledMovement"}));
	startBattle();
	beginCombat();
	place(SpellID::FIRE_WALL, "core:fireWallTrigger", BattleHex(12, 9));
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 5), 20);
	ASSERT_TRUE(attacker && defender);
	const BattleHex from(9, 5);
	const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
	EXPECT_EQ(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {from, distance}).unsupported,
		"a path through other units");
	remove(attacker, defender);
	clear();
}

TEST_F(EngagementPathTest, StationaryAttackerOnFireWallRefusesStandingHexTrigger)
{
	startGame();
	startBattle();
	beginCombat();
	// Fire Wall under a stationary melee attacker: the server triggers it after the blows, and
	// the engagement refuses by name (not pre-first-blow).
	place(SpellID::FIRE_WALL, "core:fireWallTrigger", BattleHex(5, 5));
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 20);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	blockRetaliation(attacker);
	const auto melee = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	EXPECT_EQ(melee.unsupported, "a standing-hex obstacle trigger");
	EXPECT_FALSE(melee.actsBeforeFirstBlow);
	const int64_t hpBefore = attacker->getAvailableHealth();
	ASSERT_TRUE(attack(attacker, defender->getPosition()));
	EXPECT_LT(attacker->getAvailableHealth(), hpBefore) << "the server fired the standing-hex Fire Wall";
	remove(attacker, defender);

	// Stationary shooter standing on Fire Wall: rangedEngagement also refuses by name.
	auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(5, 5), 20);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(12, 5), 20);
	ASSERT_TRUE(shooter && target);
	calm(shooter, target);
	const auto volley = battle::engagement::rangedEngagement(*battle(), *shooter, *target);
	EXPECT_EQ(volley.unsupported, "a standing-hex obstacle trigger");
	EXPECT_FALSE(volley.actsBeforeFirstBlow);
	remove(shooter, target);
	clear();
}

TEST_F(EngagementPathTest, DescribeMoveCoversPlainMovesObstaclesAndOverwatch)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"overwatch"}));
	startBattle();
	beginCombat();

	// 1. Plain voluntary move through Fire Wall: describeMove splits at the obstacle and server moveStack consumes it.
	place(SpellID::FIRE_WALL, "core:fireWallTrigger", BattleHex(6, 5));
	auto * mover = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
	ASSERT_TRUE(mover);
	const BattleHex dest(9, 5);
	const auto firePlan = battle::engagement::path::describeMove(*battle(), *mover, dest,
		battle::engagement::MoveKind::VOLUNTARY, true, static_cast<int>(mover->getMovementRange()));
	EXPECT_EQ(firePlan.kind, battle::engagement::MoveKind::VOLUNTARY);
	EXPECT_EQ(firePlan.distance, 4);
	EXPECT_GE(firePlan.segments.size(), 2u);
	ASSERT_EQ(firePlan.hazards.size(), 1u);
	EXPECT_EQ(firePlan.hazards.front().obstacle, obstacleId);
	EXPECT_FALSE(firePlan.hazards.front().stops);
	const int64_t hpBefore = mover->getAvailableHealth();
	battle()->activeStack = mover->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(mover->unitSide()),
		BattleAction::makeMove(mover, dest)));
	EXPECT_EQ(mover->getPosition(), dest);
	EXPECT_LT(mover->getAvailableHealth(), hpBefore) << "moveStack triggered Fire Wall along described segment";
	remove(mover, nullptr);
	clear();

	// 2. Plain voluntary move stopped by hidden Quicksand (non-native terrain so the mover walks into it).
	place(SpellID::QUICKSAND, "", BattleHex(6, 5), true, true);
	mover = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
	ASSERT_TRUE(mover);
	const auto sand = battle()->battleGetObstacleByID(obstacleId);
	ASSERT_TRUE(sand);
	for(const auto terrain : {ETerrainId::DIRT, ETerrainId::SAND, ETerrainId::GRASS, ETerrainId::SNOW, ETerrainId::SWAMP})
	{
		battle()->terrainType = terrain;
		if(!battle()->battleIsObstacleVisibleForSide(*sand, BattleSide::ATTACKER))
			break;
	}
	ASSERT_FALSE(battle()->battleIsObstacleVisibleForSide(*sand, BattleSide::ATTACKER));
	const auto sandPlan = battle::engagement::path::describeMove(*battle(), *mover, dest,
		battle::engagement::MoveKind::VOLUNTARY, true, static_cast<int>(mover->getMovementRange()));
	EXPECT_GE(sandPlan.segments.size(), 2u);
	ASSERT_EQ(sandPlan.hazards.size(), 1u);
	EXPECT_TRUE(sandPlan.hazards.front().stops);
	battle()->activeStack = mover->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(mover->unitSide()),
		BattleAction::makeMove(mover, dest)));
	EXPECT_EQ(mover->getPosition(), BattleHex(6, 5)) << "moveStack stopped on described Quicksand segment";
	remove(mover, nullptr);
	clear();

	// 3. Plain voluntary move drawing Overwatch shot along the described segment.
	auto * shooter = addStack(BattleSide::DEFENDER, creatureByName("core:archer"), BattleHex(14, 2), 20);
	ASSERT_TRUE(shooter);
	spend(shooter, [this](battle::CUnitState & state)
	{
		state.battlecraftOverwatchReadyRound = battle()->getRound();
		state.battlecraftOverwatchUsedRound = -1;
		state.shots.reset();
	});
	mover = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
	ASSERT_TRUE(mover);
	const auto owPlan = battle::engagement::path::describeMove(*battle(), *mover, dest,
		battle::engagement::MoveKind::VOLUNTARY, true, static_cast<int>(mover->getMovementRange()));
	EXPECT_EQ(owPlan.overwatch.size(), 1u);
	EXPECT_TRUE(std::ranges::any_of(owPlan.segments, [id = shooter->unitId()](const auto & seg)
	{
		return vstd::contains(seg.overwatchReactors, id);
	}));
	const int64_t hpBeforeOw = mover->getAvailableHealth();
	battle()->activeStack = mover->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(mover->unitSide()),
		BattleAction::makeMove(mover, dest)));
	EXPECT_LT(mover->getAvailableHealth(), hpBeforeOw) << "moveStack fired Overwatch on described segment";
	remove(mover, shooter);
}

TEST_F(EngagementPathTest, DescribeForcedMoveCoversObstaclesWithoutOverwatch)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"overwatch"}));
	startBattle();
	beginCombat();

	auto * shooter = addStack(BattleSide::DEFENDER, creatureByName("core:archer"), BattleHex(14, 2), 20);
	ASSERT_TRUE(shooter);
	spend(shooter, [this](battle::CUnitState & state)
	{
		state.battlecraftOverwatchReadyRound = battle()->getRound();
		state.battlecraftOverwatchUsedRound = -1;
		state.shots.reset();
	});
	place(SpellID::FIRE_WALL, "core:fireWallTrigger", BattleHex(7, 5));
	auto * pushed = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
	ASSERT_TRUE(pushed);

	const std::vector<BattleHex> trajectory{BattleHex(6, 5), BattleHex(7, 5), BattleHex(8, 5)};
	const auto forced = battle::engagement::path::describeForcedMove(*battle(), *pushed, trajectory);
	EXPECT_EQ(forced.kind, battle::engagement::MoveKind::FORCED);
	EXPECT_EQ(forced.distance, 3);
	EXPECT_EQ(forced.destination, BattleHex(8, 5));
	EXPECT_TRUE(forced.overwatch.empty()) << "forced displacement draws no Overwatch";
	ASSERT_EQ(forced.hazards.size(), 1u);
	EXPECT_EQ(forced.hazards.front().obstacle, obstacleId);
	EXPECT_EQ(forced.segments.size(), 2u);
	remove(pushed, shooter);
	clear();
}
