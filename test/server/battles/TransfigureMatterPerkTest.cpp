/*
 * TransfigureMatterPerkTest.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"

#include "HeroCommandFixture.h"
#include "HiddenObstacleTestUtils.h"
#include "../../hero/NewHorizonsHeroRulesFixture.h"
#include "../../spells/HistoricalCrusadeRules.h"

#include "../../../lib/GameLibrary.h"
#include "../../../lib/ObstacleHandler.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/Problem.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/effects/Effect.h"
#include "../../../lib/texts/CGeneralTextHandler.h"

namespace
{
constexpr auto spellKey = "new-horizons:transfigureMatter";
constexpr auto sorcerySkill = "new-horizons:sorceryMagic";
constexpr auto matterShaperPerk = "new-horizons:sorceryMagic.matterShaper";

JsonNode magicRulesForVersion(int version)
{
	// Reuse the complete historical spell profiles used by the schema tests.
	JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	if(version == newHorizonsMagic::RULESET_VERSION)
		rules = historicalMagicV1Rules();
	else if(version == newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION)
		rules = historicalCrusadeRules(std::move(rules), version);
	else if(version != newHorizonsMagic::CURRENT_RULESET_VERSION)
		throw std::runtime_error("Unsupported Transfigure Matter fixture version");
	rules.setModScope(GameConstants::NEW_HORIZONS_MOD_SCOPE);
	rules.setOverrideFlag(true);
	newHorizonsMagic::validateRules(rules);
	return rules;
}

int64_t expectedHealthPool(int spellPower, int64_t footprint, int coefficientPercent)
{
	return 40LL + 1LL * spellPower * coefficientPercent / 100 + 25LL * footprint; // a point of Spell Power is a rating of 20
}

SpellID transfigureMatter()
{
	return SpellID(SpellID::decode(spellKey));
}

int obstacleID(std::string_view key)
{
	int result = -1;
	LIBRARY->obstacles()->forEach([&](const ObstacleInfo * obstacle, bool & stop)
	{
		if(obstacle->getJsonKey() == key)
		{
			result = obstacle->getIndex();
			stop = true;
		}
	});
	return result;
}
}

class TransfigureMatterPerkTest : public HeroCommandFixture
{
protected:
	int magicRulesVersion = newHorizonsMagic::CURRENT_RULESET_VERSION;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
		useCommands = false;
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, magicRulesForVersion(magicRulesVersion));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		// The no-Command hero context has no class weights. Retain the active
		// Matter Shaper definition with the matching unweighted offer policy.
		captureLegacyPerkOfferPolicy(*loaded);
	}

	void prepare(bool selectMatterShaper, int spellPower, bool healthArtifact = false, int sorceryRank = 1)
	{
		startGame();

		const auto spell = transfigureMatter();
		ASSERT_GE(spell.getNum(), 0);
		const auto sorcery = SecondarySkill::decode(sorcerySkill);
		ASSERT_GE(sorcery, 0);
		ASSERT_EQ(gameState()->getMagicRules()["rulesetVersion"].Integer(), magicRulesVersion);
		setSpellPowerRating(attackerSideHero, spellPower);
		attackerSideHero->setSecSkillLevel(SecondarySkill(sorcery), sorceryRank, ChangeValueMode::ABSOLUTE);
		if(selectMatterShaper)
			attackerSideHero->applyPerkSelection({sorcerySkill, matterShaperPerk});
		ASSERT_EQ(attackerSideHero->hasActivePerk(sorcerySkill, matterShaperPerk), selectMatterShaper);
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		if(healthArtifact)
			giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:ringOfVitality")), ArtifactPosition::MISC1);
		attackerSideHero->addSpellToSpellbook(spell);
		setTestSpellPointTotal(attackerSideHero, 100);

		startBattle();
		beginCombat();

		active = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(2, 5), 1);
		enemy = addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(14, 5), 1);
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit != active && unit != enemy)
				remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);

		activateStack(active);
	}

	void activateStack(const CStack * stack)
	{
		BattleSetActiveStack activate;
		activate.battleID = BattleID(0);
		activate.stack = stack->unitId();
		activate.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activate);
	}

	std::shared_ptr<CObstacleInstance> addPhysicalObstacle(int uniqueID, BattleHex position, std::string_view obstacleKey = "core:0")
	{
		auto obstacle = std::make_shared<CObstacleInstance>();
		obstacle->uniqueID = uniqueID;
		obstacle->ID = obstacleID(obstacleKey);
		EXPECT_GE(obstacle->ID, 0);
		obstacle->pos = position;
		obstacle->obstacleType = CObstacleInstance::USUAL;
		battle()->obstacles.push_back(obstacle);
		return obstacle;
	}

	std::shared_ptr<CObstacleInstance> addRejectedObstacle(CObstacleInstance::EObstacleType type, int id, BattleHex position)
	{
		auto obstacle = std::make_shared<CObstacleInstance>();
		obstacle->uniqueID = id;
		obstacle->ID = 0;
		obstacle->pos = position;
		obstacle->obstacleType = type;
		battle()->obstacles.push_back(obstacle);
		return obstacle;
	}

	bool castAt(BattleHex position)
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = transfigureMatter();
		action.aimToHex(position);
		const auto accepted = gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
		return accepted;
	}

	std::vector<const battle::Unit *> diamondGolems() const
	{
		std::vector<const battle::Unit *> result;
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit->unitType() && unit->unitType()->getJsonKey() == "core:diamondGolem")
				result.push_back(unit);
		return result;
	}

	void expectLegacyMagicRulesKeepBasePowerTerm(int version)
	{
		magicRulesVersion = version;
		constexpr int spellPower = 41;
		prepare(false, spellPower, false, MasteryLevel::EXPERT);
		const auto obstacle = addPhysicalObstacle(20, BattleHex(8, 5));
		const auto footprint = static_cast<int64_t>(obstacle->getAffectedTiles().size());
		const auto * spell = transfigureMatter().toSpell();
		const auto coefficient = newHorizonsMagic::spellPowerCoefficientPercent(
			battle()->getMagicRules(), attackerSideHero, spell->getId());
		ASSERT_EQ(coefficient, 100);
		const auto expectedHealth = expectedHealthPool(spellPower, footprint, coefficient);
						const auto preview = battle()->getSpellEffectValue(spell, attackerSideHero, spells::Mode::HERO,
							obstacle->getAffectedTiles().front());
		ASSERT_NE(preview, nullptr);
		EXPECT_EQ(preview->hpDelta, expectedHealth);

		ASSERT_TRUE(castAt(obstacle->pos));
		const auto golems = diamondGolems();
		ASSERT_EQ(golems.size(), 1u);
		EXPECT_EQ(golems.front()->getAvailableHealth(), expectedHealth);
	}

	CStack * active = nullptr;
	CStack * enemy = nullptr;
};

TEST_F(TransfigureMatterPerkTest, CanonicalManaCostIsFourAtEverySorceryRank)
{
	startGame();
	const auto spell = transfigureMatter();
	ASSERT_NE(spell, SpellID::NONE);
	for(int mastery = 0; mastery < 4; ++mastery)
		EXPECT_EQ(newHorizonsMagic::spellCost(gameState()->getMagicRules(), spell, mastery), 12);
}

TEST_F(TransfigureMatterPerkTest, ConvertsPhysicalFootprintIntoExactTemporaryGolemHealth)
{
	constexpr int spellPower = 40;
	prepare(false, spellPower);
	const auto obstacle = addPhysicalObstacle(20, BattleHex(8, 5));
	const auto footprint = static_cast<int64_t>(obstacle->getAffectedTiles().size());
	const auto spell = transfigureMatter();
	ASSERT_EQ(attackerSideHero->getEffectPower(spell.toSpell()), spellPower);
	const auto coefficient = newHorizonsMagic::spellPowerCoefficientPercent(
		battle()->getMagicRules(), attackerSideHero, spell);
	ASSERT_EQ(coefficient, 115);
	const auto expectedHealth = expectedHealthPool(spellPower, footprint, coefficient);
	const auto maxHealth = static_cast<int64_t>(creatureByName("core:diamondGolem").toEntity(LIBRARY)->getMaxHealth());
	const auto expectedCount = (expectedHealth + maxHealth - 1) / maxHealth;
	const auto manaBefore = attackerSideHero->getManaAvailable();

	ASSERT_GT(footprint, 1);
	ASSERT_TRUE(castAt(obstacle->pos));

	const auto golems = diamondGolems();
	ASSERT_EQ(golems.size(), 1u);
	EXPECT_EQ(golems.front()->getCount(), expectedCount);
	EXPECT_EQ(golems.front()->getTotalHealth(), expectedCount * maxHealth);
	EXPECT_EQ(golems.front()->getAvailableHealth(), expectedHealth);
	EXPECT_NE(expectedHealth % maxHealth, 0);
	EXPECT_TRUE(golems.front()->isSummoned());
	EXPECT_EQ(golems.front()->getPosition(), obstacle->pos);
	EXPECT_TRUE(battle()->obstacles.empty());
	EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBefore - 12);
}

TEST_F(TransfigureMatterPerkTest, OnlyMinesTheCasterSeesTakeTheRoomOfTheGolems)
{
	prepare(false, 40);
	const auto obstacle = addPhysicalObstacle(20, BattleHex(8, 5));
	std::vector<std::shared_ptr<SpellCreatedObstacle>> mines;
	for(const auto hex : obstacle->getAffectedTiles())
		mines.push_back(hiddenObstacles::place(*battle(), SpellID::LAND_MINE, BattleSide::DEFENDER, hex));
	for(const auto & mine : mines)
		mine->revealed = true;
	EXPECT_FALSE(castAt(obstacle->pos));
	for(const auto & mine : mines)
		mine->revealed = false;
	EXPECT_TRUE(castAt(obstacle->pos));
	EXPECT_EQ(diamondGolems().size(), 1u);
}

TEST_F(TransfigureMatterPerkTest, SchoolRankScalesOnlySpellPowerTermAndPreviewMatchesCast)
{
	constexpr int spellPower = 41;
	prepare(false, spellPower);
	const auto obstacle = addPhysicalObstacle(20, BattleHex(8, 5));
	const auto footprint = static_cast<int64_t>(obstacle->getAffectedTiles().size());
	const auto * spell = transfigureMatter().toSpell();
	const auto sorcery = SecondarySkill::decode(sorcerySkill);
	ASSERT_GE(sorcery, 0);

	for(int rank = MasteryLevel::NONE; rank <= MasteryLevel::EXPERT; ++rank)
	{
		attackerSideHero->setSecSkillLevel(SecondarySkill(sorcery), rank, ChangeValueMode::ABSOLUTE);
		const auto rankCoefficient = newHorizonsMagic::schoolRankPowerCoefficientPercent(
			battle()->getMagicRules(), rank);
		const auto coefficient = newHorizonsMagic::spellPowerCoefficientPercent(
			battle()->getMagicRules(), attackerSideHero, spell->getId());
		ASSERT_EQ(coefficient, rankCoefficient);

		const auto preview = battle()->getSpellEffectValue(spell, attackerSideHero, spells::Mode::HERO,
			obstacle->getAffectedTiles().front());
		ASSERT_NE(preview, nullptr);
		EXPECT_EQ(preview->hpDelta, expectedHealthPool(spellPower, footprint, coefficient)) << "school rank " << rank;
	}

	const auto expertCoefficient = newHorizonsMagic::spellPowerCoefficientPercent(
		battle()->getMagicRules(), attackerSideHero, spell->getId());
	const auto expectedHealth = expectedHealthPool(spellPower, footprint, expertCoefficient);
	ASSERT_TRUE(castAt(obstacle->pos));
	const auto golems = diamondGolems();
	ASSERT_EQ(golems.size(), 1u);
	EXPECT_EQ(golems.front()->getAvailableHealth(), expectedHealth);
	EXPECT_TRUE(battle()->obstacles.empty());
}

TEST_F(TransfigureMatterPerkTest, OnlyOneStackOfTransfiguredGolemsStandsAtATime)
{
	prepare(false, 40);
	addStack(BattleSide::ATTACKER, creatureByName("core:diamondGolem"), BattleHex(2, 8), 1); // the army's own, not summoned
	const auto first = addPhysicalObstacle(20, BattleHex(8, 5));
	const auto second = addPhysicalObstacle(21, BattleHex(8, 8));
	ASSERT_TRUE(castAt(first->pos));
	ASSERT_EQ(diamondGolems().size(), 2u);
	const auto * summoned = diamondGolems().back();

	for(int round = 0; round < 2; ++round)
	{
		advanceRound();
		activateStack(active);
		const auto manaBefore = attackerSideHero->getManaAvailable();
		spells::detail::ProblemImpl problem;
		EXPECT_FALSE(transfigureMatter().toSpell()->canBeCast(problem, battle(), spells::Mode::HERO, attackerSideHero));
		std::vector<std::string> reasons;
		problem.getAll(reasons);
		ASSERT_EQ(reasons.size(), 1u);
		EXPECT_EQ(reasons.front(), LIBRARY->generaltexth->translate("new-horizons.transfigureMatter.golemsStand"));
		EXPECT_FALSE(castAt(second->pos));
		EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBefore);
		EXPECT_EQ(battle()->obstacles.size(), 1u);
		EXPECT_EQ(diamondGolems().size(), 2u);
	}

	auto dead = summoned->acquireState();
	int64_t damage = dead->getAvailableHealth();
	dead->damage(damage);
	BattleUnitsChanged kill;
	kill.battleID = BattleID(0);
	kill.changedStacks.emplace_back(summoned->unitId(), UnitChanges::EOperation::UPDATE);
	kill.changedStacks.back().data = dead->save();
	kill.changedStacks.back().healthDelta = -damage;
	gameHandler->sendAndApply(kill);
	ASSERT_FALSE(summoned->alive());

	EXPECT_TRUE(castAt(second->pos));
	EXPECT_TRUE(battle()->obstacles.empty());
}

TEST_F(TransfigureMatterPerkTest, VersionTwoSnapshotKeepsBasePowerTerm)
{
	expectLegacyMagicRulesKeepBasePowerTerm(newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION);
}

TEST_F(TransfigureMatterPerkTest, MatterShaperAddsTwentyFivePercentWithIntegralRounding)
{
	constexpr int spellPower = 41;
	prepare(true, spellPower);
	const auto obstacle = addPhysicalObstacle(20, BattleHex(8, 5));
	const auto footprint = static_cast<int64_t>(obstacle->getAffectedTiles().size());
	const auto coefficient = newHorizonsMagic::spellPowerCoefficientPercent(
		battle()->getMagicRules(), attackerSideHero, transfigureMatter());
	const auto baseHealth = expectedHealthPool(spellPower, footprint, coefficient);
	const auto expectedHealth = baseHealth * 5 / 4; // integer health uses floor rounding

	ASSERT_TRUE(attackerSideHero->hasActivePerk(sorcerySkill, matterShaperPerk));
	ASSERT_TRUE(castAt(obstacle->pos));

	const auto golems = diamondGolems();
	ASSERT_EQ(golems.size(), 1u);
	EXPECT_EQ(golems.front()->getAvailableHealth(), expectedHealth);
	EXPECT_TRUE(battle()->obstacles.empty());
}

TEST_F(TransfigureMatterPerkTest, HealthBonusesDoNotInflateCanonicalAggregatePool)
{
	constexpr int spellPower = 40;
	prepare(false, spellPower, true);
	const auto obstacle = addPhysicalObstacle(20, BattleHex(8, 5));
	const auto coefficient = newHorizonsMagic::spellPowerCoefficientPercent(
		battle()->getMagicRules(), attackerSideHero, transfigureMatter());
	const auto expectedHealth = expectedHealthPool(spellPower,
		static_cast<int64_t>(obstacle->getAffectedTiles().size()), coefficient);
	const auto * spell = transfigureMatter().toSpell();
	const auto preview = battle()->getSpellEffectValue(spell, attackerSideHero, spells::Mode::HERO,
		obstacle->getAffectedTiles().front());
	const auto effectiveMaxHealth = creatureByName("core:diamondGolem").toEntity(LIBRARY)->getMaxHealth() + 1;
	const auto expectedCount = (expectedHealth + effectiveMaxHealth - 1) / effectiveMaxHealth;
	ASSERT_NE(preview, nullptr);
	EXPECT_EQ(preview->hpDelta, expectedHealth);
	EXPECT_EQ(preview->unitsDelta, expectedCount);

	ASSERT_TRUE(castAt(obstacle->getAffectedTiles().front()));

	const auto golems = diamondGolems();
	ASSERT_EQ(golems.size(), 1u);
	EXPECT_GT(golems.front()->getMaxHealth(), creatureByName("core:diamondGolem").toEntity(LIBRARY)->getMaxHealth());
	EXPECT_EQ(golems.front()->getCount(), expectedCount);
	EXPECT_EQ(golems.front()->getAvailableHealth(), expectedHealth);
}

TEST_F(TransfigureMatterPerkTest, AnchorExcludingObstacleUsesItsRealFootprintForTargetAndPlacement)
{
	prepare(false, 40);
	const auto obstacle = addPhysicalObstacle(20, BattleHex(8, 6), "core:5"); // offsets 1, 2, 3; anchor is not blocked
	const auto footprint = obstacle->getAffectedTiles();
	ASSERT_EQ(footprint.size(), 3u);
	ASSERT_FALSE(footprint.contains(obstacle->pos));
	const auto coefficient = newHorizonsMagic::spellPowerCoefficientPercent(
		battle()->getMagicRules(), attackerSideHero, transfigureMatter());
	const auto expectedHealth = expectedHealthPool(40, static_cast<int64_t>(footprint.size()), coefficient);

	ASSERT_TRUE(castAt(footprint.back()));

	const auto golems = diamondGolems();
	ASSERT_EQ(golems.size(), 1u);
	EXPECT_TRUE(footprint.contains(golems.front()->getPosition()));
	EXPECT_EQ(golems.front()->getAvailableHealth(), expectedHealth);
	EXPECT_TRUE(battle()->obstacles.empty());
}

TEST_F(TransfigureMatterPerkTest, OneHexAnchorExcludingObstacleRejectsOccupiedPlacementAtomically)
{
	prepare(false, 40);
	const auto obstacle = addPhysicalObstacle(20, BattleHex(9, 6), "core:8"); // offset -16; anchor is not blocked
	const auto footprint = obstacle->getAffectedTiles();
	ASSERT_EQ(footprint.size(), 1u);
	ASSERT_FALSE(footprint.contains(obstacle->pos));
	const auto target = footprint.front();
	addStack(BattleSide::ATTACKER, creatureByName("core:peasant"), target, 1);
	const auto manaBefore = attackerSideHero->getManaAvailable();
	const auto obstacleCountBefore = battle()->obstacles.size();
	const auto unitCountBefore = battle()->battleGetAllUnits(false).size();

	EXPECT_FALSE(castAt(target));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBefore);
	EXPECT_EQ(battle()->obstacles.size(), obstacleCountBefore);
	EXPECT_EQ(battle()->battleGetAllUnits(false).size(), unitCountBefore);
	EXPECT_TRUE(diamondGolems().empty());
}

TEST_F(TransfigureMatterPerkTest, InvalidObstacleCategoriesAreRejectedAtomically)
{
	prepare(false, 40);
	const BattleHex absolutePosition(8, 5);
	const BattleHex moatPosition(11, 5);
	const BattleHex magicalPosition(13, 5);
	addRejectedObstacle(CObstacleInstance::ABSOLUTE_OBSTACLE, 20, absolutePosition);
	addRejectedObstacle(CObstacleInstance::MOAT, 21, moatPosition);
	auto magical = std::make_shared<SpellCreatedObstacle>();
	magical->uniqueID = 22;
	magical->pos = magicalPosition;
	magical->customSize.insert(magicalPosition);
	battle()->obstacles.push_back(magical);
	const auto manaBefore = attackerSideHero->getManaAvailable();
	const auto obstacleCountBefore = battle()->obstacles.size();
	const auto unitCountBefore = battle()->battleGetAllUnits(false).size();

	for(const auto position : {absolutePosition, moatPosition, magicalPosition, active->getPosition()})
	{
		EXPECT_FALSE(castAt(position));
		EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBefore);
		EXPECT_EQ(battle()->obstacles.size(), obstacleCountBefore);
		EXPECT_EQ(battle()->battleGetAllUnits(false).size(), unitCountBefore);
	}
	EXPECT_TRUE(diamondGolems().empty());
}
