/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HiddenObstacleTestUtils.h"
#include "HeroCommandFixture.h"
#include "../../hero/NewHorizonsHeroRulesFixture.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/NewHorizonsMagic.h"

namespace
{
constexpr int FIRST = 70;
constexpr int SHARED = 71;

class NewHorizonsHiddenObstaclePlacementTest : public HeroCommandFixture
{
protected:
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, testHeroRules());
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		captureLegacyPerkOfferPolicy(*map);
	}

	void prepareCaster()
	{
		prepareCommands(true);
		attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 0, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, attackerSideHero->manaLimit());
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::MAGIC_SCHOOL_SKILL, BonusSource::OTHER, 3, BonusSourceID(), BonusSubtypeID(SpellSchool::ANY)));
		for(const SpellID spell : {SpellID::LAND_MINE, SpellID::QUICKSAND, SpellID::FIRE_WALL})
			attackerSideHero->addSpellToSpellbook(spell);
	}

	bool cast(SpellID spell, std::initializer_list<int> hexes)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = spell;
		for(const int hex : hexes)
			action.aimToHex(BattleHex(hex));
		if(spell == SpellID(SpellID::FIRE_WALL))
			action.spellFireWallDirection = BattleHex::RIGHT;
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}

	/// Lays the spell over FIRST and SHARED; a Fire Wall also covers the hex after them.
	bool placeOver(SpellID spell)
	{
		return spell == SpellID(SpellID::FIRE_WALL) ? cast(spell, {FIRST}) : cast(spell, {FIRST, SHARED});
	}

	std::vector<const CObstacleInstance *> placedBy(SpellID spell, BattleSide side) const
	{
		std::vector<const CObstacleInstance *> result;
		for(const auto & obstacle : battle()->obstacles)
			if(const auto * created = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());
				created && created->casterSide == side && created->ID == spell.getNum() && created->getAffectedTiles().contains(BattleHex(SHARED)))
				result.push_back(created);
		return result;
	}

	int64_t stepOnShared(BattleSide side)
	{
		auto * unit = addStack(side, creatureByName("core:pikeman"), BattleHex(SHARED), 100);
		const auto health = unit->getAvailableHealth();
		battle()->handleObstacleTriggersForUnit(*gameHandler->spellEnv, *unit);
		return health - unit->getAvailableHealth();
	}
};

/// The placed spell, and the enemy obstacle already on one of its hexes.
class NewHorizonsPlacedSpellOverObstacleTest : public NewHorizonsHiddenObstaclePlacementTest,
	public ::testing::WithParamInterface<std::tuple<const char *, const char *>>
{
protected:
	SpellID placed() const { return SpellID(SpellID::decode(std::get<0>(GetParam()))); }
	SpellID present() const { return SpellID(SpellID::decode(std::get<1>(GetParam()))); }
};
}

TEST_P(NewHorizonsPlacedSpellOverObstacleTest, AHiddenEnemyObstacleNeitherRefusesNorLeavesTheHex)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster());
	const auto hidden = hiddenObstacles::place(*battle(), present(), BattleSide::DEFENDER, BattleHex(SHARED));
	const auto mana = attackerSideHero->getManaAvailable();

	ASSERT_TRUE(placeOver(placed()));

	EXPECT_LT(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(placedBy(placed(), BattleSide::ATTACKER).size(), 1u);
	ASSERT_TRUE(hiddenObstacles::present(*battle(), hidden));
	EXPECT_FALSE(hidden->revealed);
	std::set<int> ids;
	for(const auto & obstacle : battle()->obstacles)
		EXPECT_TRUE(ids.insert(obstacle->uniqueID).second);
}

TEST_P(NewHorizonsPlacedSpellOverObstacleTest, AnObstacleTheCasterSeesStillRefuses)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster());
	auto seen = hiddenObstacles::place(*battle(), present(), BattleSide::DEFENDER, BattleHex(SHARED));
	seen->revealed = true;
	const auto mana = attackerSideHero->getManaAvailable();

	EXPECT_FALSE(placeOver(placed()));
	seen->revealed = false;
	seen->casterSide = BattleSide::ATTACKER;
	EXPECT_FALSE(placeOver(placed()));

	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(battle()->obstacles.size(), 1u);
}

INSTANTIATE_TEST_SUITE_P(Spells, NewHorizonsPlacedSpellOverObstacleTest,
	::testing::Combine(::testing::Values("core:landMine", "core:quicksand", "core:fireWall"),
		::testing::Values("core:landMine", "core:quicksand")),
	[](const auto & info)
	{
		const std::string placed = std::get<0>(info.param);
		const std::string present = std::get<1>(info.param);
		return placed.substr(placed.find(':') + 1) + "Over" + present.substr(present.find(':') + 1);
	});

TEST_F(NewHorizonsHiddenObstaclePlacementTest, EachSideSetsOffOnlyTheOtherSidesMineOnASharedHex)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster());
	const auto theirs = hiddenObstacles::place(*battle(), SpellID::LAND_MINE, BattleSide::DEFENDER, BattleHex(SHARED));
	const auto ours = hiddenObstacles::place(*battle(), SpellID::LAND_MINE, BattleSide::ATTACKER, BattleHex(SHARED));

	EXPECT_EQ(stepOnShared(BattleSide::ATTACKER), hiddenObstacles::MINE_DAMAGE);
	EXPECT_FALSE(hiddenObstacles::present(*battle(), theirs));
	EXPECT_TRUE(hiddenObstacles::present(*battle(), ours));
	EXPECT_EQ(stepOnShared(BattleSide::ATTACKER), 0);
	EXPECT_EQ(stepOnShared(BattleSide::DEFENDER), hiddenObstacles::MINE_DAMAGE);
	EXPECT_TRUE(battle()->obstacles.empty());
}

TEST_F(NewHorizonsHiddenObstaclePlacementTest, QuicksandAndAMineOnOneHexBothActInEitherOrder)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster());
	for(const bool sandFirst : {true, false})
	{
		std::shared_ptr<SpellCreatedObstacle> sand;
		if(sandFirst)
			sand = hiddenObstacles::place(*battle(), SpellID::QUICKSAND, BattleSide::DEFENDER, BattleHex(SHARED));
		const auto mine = hiddenObstacles::place(*battle(), SpellID::LAND_MINE, BattleSide::DEFENDER, BattleHex(SHARED));
		if(!sandFirst)
			sand = hiddenObstacles::place(*battle(), SpellID::QUICKSAND, BattleSide::DEFENDER, BattleHex(SHARED));

		EXPECT_EQ(stepOnShared(BattleSide::ATTACKER), hiddenObstacles::MINE_DAMAGE);
		EXPECT_FALSE(hiddenObstacles::present(*battle(), mine));
		EXPECT_TRUE(sand->revealed);
		battle()->obstacles.clear();
	}
}

TEST_F(NewHorizonsHiddenObstaclePlacementTest, AFireWallBurnsAndTheMineUnderItStillGoesOff)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster());
	ASSERT_TRUE(placeOver(SpellID::FIRE_WALL));
	const auto burn = stepOnShared(BattleSide::ATTACKER);
	ASSERT_GT(burn, 0);
	const auto mine = hiddenObstacles::place(*battle(), SpellID::LAND_MINE, BattleSide::DEFENDER, BattleHex(SHARED));

	EXPECT_EQ(stepOnShared(BattleSide::ATTACKER), burn + hiddenObstacles::MINE_DAMAGE);
	EXPECT_FALSE(hiddenObstacles::present(*battle(), mine));
	EXPECT_EQ(battle()->obstacles.size(), 1u);
}

TEST_F(NewHorizonsHiddenObstaclePlacementTest, TheServerAndThePlayerAgreeOnEveryHex)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster());
	auto side = BattleSide::DEFENDER;
	for(int tile = 0; tile < GameConstants::BFIELD_SIZE; tile += 3)
		if(const BattleHex hex(tile); hex.isAvailable() && !battle()->battleGetUnitByPos(hex, true))
		{
			hiddenObstacles::place(*battle(), tile % 2 ? SpellID::LAND_MINE : SpellID::QUICKSAND, side, hex);
			side = CBattleInfoEssentials::otherSide(side);
		}
	for(const auto caster : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const CPlayerBattleCallback view(battle(), battle()->sideToPlayer(caster));
		int refused = 0;
		for(int tile = 0; tile < GameConstants::BFIELD_SIZE; ++tile)
		{
			const bool seen = newHorizonsMagic::placedSpellHexIsLegal(view, BattleHex(tile), caster);
			EXPECT_EQ(newHorizonsMagic::placedSpellHexIsLegal(*battle(), BattleHex(tile), caster), seen) << tile;
			// Naming the other side never makes a player's own view tell more.
			EXPECT_EQ(newHorizonsMagic::placedSpellHexIsLegal(view, BattleHex(tile), CBattleInfoEssentials::otherSide(caster)), seen) << tile;
			refused += !seen;
		}
		EXPECT_GT(refused, 0);
	}
}

TEST(BattleActionTextTest, NamesTheTypeTheHexesAndTheDirection)
{
	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::DEFENDER;
	action.aimToHex(BattleHex(FIRST));
	action.aimToHex(BattleHex(SHARED));
	EXPECT_NE(action.toString().find("side '1'"), std::string::npos);
	EXPECT_NE(action.toString().find("actionType 'hero spell'"), std::string::npos);
	EXPECT_NE(action.toString().find("target {70,71,}}"), std::string::npos);
	action.spellFireWallDirection = BattleHex::RIGHT;
	EXPECT_NE(action.toString().find("direction " + std::to_string(static_cast<int>(BattleHex::RIGHT))), std::string::npos);
}

TEST_F(NewHorizonsHiddenObstaclePlacementTest, ASharedHexSurvivesSavingAndLoading)
{
	ASSERT_NO_FATAL_FAILURE(prepareCaster());
	const auto theirs = hiddenObstacles::place(*battle(), SpellID::LAND_MINE, BattleSide::DEFENDER, BattleHex(SHARED));
	const auto ours = hiddenObstacles::place(*battle(), SpellID::QUICKSAND, BattleSide::ATTACKER, BattleHex(SHARED));

	CMemorySerializer memory;
	memory.oser.version = ESerializationVersion::CURRENT;
	memory.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(memory.oser & battle()->obstacles);
	decltype(battle()->obstacles) restored;
	ASSERT_NO_THROW(memory.iser & restored);
	ASSERT_EQ(restored.size(), 2u);
	for(size_t index = 0; index < restored.size(); ++index)
	{
		const auto & expected = index == 0 ? theirs : ours;
		const auto * created = dynamic_cast<const SpellCreatedObstacle *>(restored[index].get());
		ASSERT_NE(created, nullptr);
		EXPECT_EQ(created->uniqueID, expected->uniqueID);
		EXPECT_EQ(created->ID, expected->ID);
		EXPECT_EQ(created->casterSide, expected->casterSide);
		EXPECT_TRUE(created->hidden);
		EXPECT_FALSE(created->revealed);
		EXPECT_TRUE(created->getAffectedTiles().contains(BattleHex(SHARED)));
	}
}
