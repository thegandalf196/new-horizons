/*
 * Part of VCMI / New Horizons.
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "NewHorizonsAerialSupremacyFixture.h"
#include "../../../lib/battle/AttackForecastScope.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"

TEST_F(NewHorizonsAerialSupremacyBattleTest, OrdinaryCounterKeepsOriginAndUsesOneExistingRetaliation)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(newHorizonsHeroes::aerialSupremacyEnabled(defenderSideHero));
	const auto origin = griffin->getPosition();
	const auto counters = griffin->counterAttacks.available();
	const auto excursion = newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter);
	ASSERT_TRUE(excursion);
	EXPECT_NE(excursion->landing, origin);
	ASSERT_TRUE(shoot());
	EXPECT_EQ(griffin->getPosition(), origin);
	EXPECT_EQ(griffin->counterAttacks.available(), counters - 1);
	EXPECT_EQ(griffin->aerialRetaliationRound, battle()->getRound());
	ASSERT_EQ(server.attacks.size(), 2);
	EXPECT_TRUE(server.attacks.back().counter());
	EXPECT_FALSE(server.attacks.back().shot());
	ASSERT_TRUE(server.attacks.back().aerialExcursion);
	EXPECT_EQ(server.attacks.back().aerialExcursion->origin, origin);
	EXPECT_FALSE(newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter));
}
TEST_F(NewHorizonsAerialSupremacyBattleTest, HistoricalAbsenceKeepsOldSpecialtyAndNoExcursion)
{
	captured = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_FALSE(newHorizonsHeroes::hasAerialSupremacy(defenderSideHero));
	EXPECT_FALSE(newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter));
	ASSERT_TRUE(shoot());
	ASSERT_EQ(server.attacks.size(), 1);
	EXPECT_EQ(griffin->aerialRetaliationRound, -1);
}
TEST_F(NewHorizonsAerialSupremacyBattleTest, RoyalIgnoresRegularAerialRoundLimit)
{
	ASSERT_NO_FATAL_FAILURE(prepare(true));
	griffin->aerialRetaliationRound = battle()->getRound();
	EXPECT_TRUE(newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter));
	EXPECT_TRUE(griffin->counterAttacks.canUse());
}
TEST_F(NewHorizonsAerialSupremacyBattleTest, RangeBlockerAndStaleGeometryRejectWithoutMutation)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto planned = newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter);
	ASSERT_TRUE(planned);
	const auto before = griffin->save();
	battle()->moveUnit(shooter->unitId(), BattleHex(1, 1));
	EXPECT_FALSE(newHorizonsAerialSupremacy::matches(*battle(), *planned));
	EXPECT_THROW(newHorizonsAerialSupremacy::validate(*battle(), *planned), std::runtime_error);
	EXPECT_EQ(griffin->save(), before);
}
TEST(NewHorizonsAerialSupremacyShapeTest, RejectsMalformedRoundAndIdentity)
{
	newHorizonsAerialSupremacy::Excursion valid{1, 2, BattleHex(10, 5), BattleHex(6, 5), BattleHex(5, 5), 1};
	EXPECT_NO_THROW(valid.validateShape());
	valid.opponent = valid.actor;
	EXPECT_THROW(valid.validateShape(), std::runtime_error);
	JsonNode snapshot;
	snapshot["state"]["aerialRetaliationRound"].Integer() = -2;
	EXPECT_THROW(newHorizonsAerialSupremacy::hasRoundState(snapshot), std::runtime_error);
	snapshot["state"].Struct().erase("aerialRetaliationRound");
	EXPECT_FALSE(newHorizonsAerialSupremacy::hasRoundState(snapshot));
}
TEST_F(NewHorizonsAerialSupremacyBattleTest, FirstStrikeExecutesOnePhysicalCounterBeforeOpeningShot)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	griffin->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::FIRST_STRIKE, BonusSource::OTHER, 1, BonusSourceID()));
	const auto origin = griffin->getPosition();
	ASSERT_TRUE(shoot());
	ASSERT_EQ(server.attacks.size(), 1);
	EXPECT_TRUE(server.attacks.front().counter());
	EXPECT_FALSE(server.attacks.front().shot());
	EXPECT_FALSE(shooter->alive());
	EXPECT_EQ(griffin->getPosition(), origin);
}
TEST_F(NewHorizonsAerialSupremacyBattleTest, RegularAerialLimitIsCopiedAndExpiresByRoundComparisonOnly)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_EQ(griffin->counterAttacks.total(), 2);
	griffin->aerialRetaliationRound = battle()->getRound();
	const auto copy = griffin->acquireState();
	EXPECT_EQ(copy->aerialRetaliationRound, griffin->aerialRetaliationRound);
	EXPECT_FALSE(newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter));
	EXPECT_EQ(griffin->counterAttacks.available(), 2);
	griffin->aerialRetaliationRound = battle()->getRound() - 1;
	EXPECT_TRUE(newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter));
	EXPECT_EQ(copy->aerialRetaliationRound, battle()->getRound());
}
TEST_F(NewHorizonsAerialSupremacyBattleTest, IncomingRangedRetaliationBlockPreservesOrdinaryResources)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	shooter->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::BLOCKS_RANGED_RETALIATION, BonusSource::OTHER, 1, BonusSourceID()));
	const auto before = griffin->counterAttacks.available();
	EXPECT_FALSE(newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter));
	ASSERT_TRUE(shoot());
	EXPECT_EQ(server.attacks.size(), 1);
	EXPECT_EQ(griffin->counterAttacks.available(), before);
	EXPECT_EQ(griffin->aerialRetaliationRound, -1);
}

TEST_F(NewHorizonsAerialSupremacyBattleTest, StackDescriptorRoundtripPreservesMarkerAndOldReadClearsReusedState)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	griffin->aerialRetaliationRound = battle()->getRound();
	CMemorySerializer current;
	current.iser.cb = gameState().get();
	current.oser & *griffin;
	CStack loaded;
	current.iser & loaded;
	EXPECT_EQ(loaded.aerialRetaliationRound, griffin->aerialRetaliationRound);
	griffin->aerialRetaliationRound = -1;
	CMemorySerializer historical;
	historical.oser.version = historical.iser.version = ESerializationVersion::NEW_HORIZONS_PARALYZING_GAZE;
	historical.iser.cb = gameState().get();
	historical.oser & *griffin;
	historical.iser & loaded;
	EXPECT_EQ(loaded.aerialRetaliationRound, -1);
}
TEST_F(NewHorizonsAerialSupremacyBattleTest, ShooterFootprintMustBeWithinRangeEvenWhenAdjacentLandingIsReachable)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto range = griffin->getMovementRange(0);
	ASSERT_GT(range, 0);
	ASSERT_LT(range, 9);
	const BattleHex beyond(10 - range - 1, 5);
	battle()->moveUnit(shooter->unitId(), beyond);
	uint32_t footprintDistance = ReachabilityInfo::INFINITE_DIST;
	for(const auto & actorHex : griffin->getHexes())
		for(const auto & targetHex : shooter->getHexes())
			footprintDistance = std::min<uint32_t>(footprintDistance, BattleHex::getDistance(actorHex, targetHex));
	ASSERT_EQ(footprintDistance, range + 1);
	const auto reach = battle()->getReachability(griffin);
	const BattleHex adjacent(10 - range, 5);
	ASSERT_LE(reach.distances[adjacent.toInt()], range);
	ASSERT_TRUE(reach.accessibility.accessibleForMovementEndpoint(adjacent, griffin->doubleWide(), griffin->unitSide()));
	EXPECT_FALSE(newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter));
	EXPECT_EQ(griffin->aerialRetaliationRound, -1);
}

TEST_F(NewHorizonsAerialSupremacyBattleTest, AVolleyForecastReadsNoHiddenObstacleAndKeepsTheFlightsPlace)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const CPlayerBattleCallback view(battle(), PlayerColor(0));
	const auto before = battle::engagement::rangedEngagement(view, *shooter, *griffin);
	// The Griffins' side lays hidden Quicksand beside the archer, where a flight could land.
	SpellCreatedObstacle quicksand;
	quicksand.uniqueID = 7101;
	quicksand.ID = SpellID::QUICKSAND;
	quicksand.pos = BattleHex(6, 5);
	quicksand.casterSide = BattleSide::DEFENDER;
	quicksand.turnsRemaining = 3;
	quicksand.spellLevel = 1;
	quicksand.casterSpellPower = 1;
	quicksand.casterPowerDivisor = 1;
	quicksand.passable = true;
	quicksand.trap = true;
	quicksand.hidden = true;
	quicksand.customSize.insert(quicksand.pos);
	BattleObstaclesChanged packet;
	packet.battleID = battle()->getBattleID();
	packet.change = ObstacleChanges(quicksand.uniqueID, BattleChanges::EOperation::ADD);
	quicksand.toInfo(packet.change);
	gameHandler->sendAndApply(packet);
	const auto after = battle::engagement::rangedEngagement(view, *shooter, *griffin);
	EXPECT_EQ(after.blows, before.blows);
	EXPECT_EQ(after.unsupported, before.unsupported);
	// Inside a forecast the archer's player still reaches the Griffins' moves from its own side,
	// so it neither reads their hidden obstacles nor asks for them (which would log a warning).
	{
		const AttackForecastScope forecastScope;
		EXPECT_EQ(view.getReachability(griffin).params.perspective, BattleSide::ATTACKER);
	}
	// The flight keeps its place in the volley even where it cannot fly yet: a shot may clear
	// its way. Such a volley is not walked.
	EXPECT_EQ(after.unsupported, "Aerial Supremacy");
	EXPECT_TRUE(std::ranges::any_of(after.blows, [this](const auto & blow)
		{ return blow.role == battle::engagement::BlowRole::RANGED_RETALIATION && blow.actor == griffin->unitId(); }));
}

TEST_F(NewHorizonsAerialSupremacyBattleTest, AFlightTheOpeningShotClearsStillAnswersIt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	// Magogs ringed by their own stacks, one of them a single Peasant. Their fireball at Griffins
	// two hexes away burns the Peasant, and the Griffins fly in where it stood.
	BattleUnitsChanged swap;
	swap.battleID = battle()->getBattleID();
	swap.changedStacks.emplace_back(shooter->unitId(), UnitChanges::EOperation::REMOVE);
	gameHandler->sendAndApply(swap);
	const BattleHex centre(5, 5);
	const BattleHex landing(6, 5);
	shooter = addStack(BattleSide::ATTACKER, creatureByName("core:magog"), centre, 20);
	ASSERT_TRUE(shooter);
	forceMaximumDamage(shooter);
	shooter->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::NO_MORALE, BonusSource::OTHER, 1, BonusSourceID()));
	battle()->moveUnit(griffin->unitId(), BattleHex(7, 5));
	ASSERT_EQ(BattleHex::getDistance(griffin->getPosition(), centre), 2);
	for(const auto & hex : centre.getNeighbouringTiles())
		if(hex != landing)
			ASSERT_TRUE(addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), hex, 500));
	const auto open = newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter);
	ASSERT_TRUE(open) << "the Griffins could fly to the one free side";
	ASSERT_EQ(open->landing, landing);
	const auto * peasant = addStack(BattleSide::ATTACKER, creatureByName("core:peasant"), landing, 1);
	ASSERT_TRUE(peasant);
	ASSERT_FALSE(newHorizonsAerialSupremacy::prepare(*battle(), griffin, shooter)) << "no free side before the shot";
	// The volley keeps the flight's place, though it cannot fly yet.
	const auto described = battle::engagement::rangedEngagement(*battle(), *shooter, *griffin);
	EXPECT_TRUE(std::ranges::any_of(described.blows, [this](const auto & blow)
		{ return blow.role == battle::engagement::BlowRole::RANGED_RETALIATION && blow.actor == griffin->unitId(); }));
	const auto origin = griffin->getPosition();
	ASSERT_TRUE(shoot());
	EXPECT_FALSE(peasant->alive());
	ASSERT_EQ(server.attacks.size(), 2u);
	EXPECT_TRUE(server.attacks.front().shot());
	EXPECT_EQ(server.attacks.front().stackAttacking, shooter->unitId());
	const auto & answer = server.attacks.back();
	EXPECT_TRUE(answer.counter());
	EXPECT_EQ(answer.stackAttacking, griffin->unitId());
	ASSERT_TRUE(answer.aerialExcursion);
	EXPECT_EQ(answer.aerialExcursion->landing, landing);
	EXPECT_EQ(griffin->getPosition(), origin);
}
