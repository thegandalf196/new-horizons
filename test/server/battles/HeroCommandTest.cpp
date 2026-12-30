/*
 * HeroCommandTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../../OriginalDataRequirement.h"
#include "HistoricalOrderFixture.h"
#include "HistoricalHasteFixture.h"
#include "HeroCommandFixture.h"
#include "../../../lib/LeadershipMode.h"
#include "../../../lib/StartInfo.h"
#include "FullGameSnapshotTypes.h"
#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/SideInBattle.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/Unit.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"

class HeroCommandTest : public HistoricalOrderFixture
{
protected:
	HeroCommandTest() { useRevisedOrders = true; }
};

class ShockAssaultTest : public HeroCommandFixture
{
protected:
	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.leadershipMode = LeadershipMode::NO;
	}
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void prepareShockAssault(bool selectPerk)
	{
		prepareCommands();
		ASSERT_EQ(gameState()->leadershipMode, LeadershipMode::NO);
		const auto decoded = SecondarySkill::decode("new-horizons:offense");
		ASSERT_GE(decoded, 0);
		attackerSideHero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		if(selectPerk)
			attackerSideHero->applyPerkSelection({
				"new-horizons:offense", "new-horizons:offense.shockAssault"});
		ASSERT_EQ(attackerSideHero->hasActivePerk(
			"new-horizons:offense", "new-horizons:offense.shockAssault"), selectPerk);
	}
};

class CounterchargeTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void prepareCountercharge(bool selectPerk)
	{
		prepareCommands();
		const int decoded = SecondarySkill::decode("new-horizons:armorer");
		ASSERT_GE(decoded, 0);
		attackerSideHero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::BASIC,
			ChangeValueMode::ABSOLUTE);
		if(selectPerk)
			attackerSideHero->applyPerkSelection({"new-horizons:armorer", "new-horizons:armorer.countercharge"});
		EXPECT_EQ(attackerSideHero->hasActivePerk("new-horizons:armorer", "new-horizons:armorer.countercharge"),
			selectPerk);
	}
};

class IronDisciplineTest : public HeroCommandFixture
{
protected:

	void attachCombatScript(CStack * unit, const std::string & scriptName, int value)
	{
		const auto script = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "script", scriptName);
		ASSERT_TRUE(script.has_value());
		unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
			BonusType::COMBAT_EVENT_TRIGGER, BonusSource::OTHER, value, BonusSourceID(),
			BonusSubtypeID(ScriptID(*script))));
	}

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons module";
	}

	bool learnedHaste = false;

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		if(learnedHaste)
			loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, historicalHasteMagicRules());
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void prepareIronDiscipline(bool selectPerk = true, bool withPriorSpell = false)
	{
		learnedHaste = withPriorSpell;
		startGame();
		const int armorer = SecondarySkill::decode(newHorizonsIronDiscipline::SKILL);
		ASSERT_GE(armorer, 0);
		attackerSideHero->setSecSkillLevel(SecondarySkill(armorer), MasteryLevel::BASIC,
			ChangeValueMode::ABSOLUTE);
		if(selectPerk)
			attackerSideHero->applyPerkSelection({newHorizonsIronDiscipline::SKILL,
				newHorizonsIronDiscipline::PERK});
		ASSERT_EQ(attackerSideHero->hasActivePerk(newHorizonsIronDiscipline::SKILL,
			newHorizonsIronDiscipline::PERK), selectPerk);

		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		defenderSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 100, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 1000);
		setTestSpellPointTotal(defenderSideHero, 1000);
		giveArtifact(defenderSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		defenderSideHero->addSpellToSpellbook(SpellID::MAGIC_ARROW);
		if(withPriorSpell)
		{
			giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
			attackerSideHero->addSpellToSpellbook(SpellID::HASTE);
		}
		startBattle();
		beginCombat();

		if(withPriorSpell)
		{
			BattleAction spell;
			spell.actionType = EActionType::HERO_SPELL;
			spell.side = BattleSide::ATTACKER;
			spell.spell = SpellID::HASTE;
			spell.aimToUnit(battle()->battleActiveUnit());
			ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), spell));
			advanceRound();
		}
	}
};

TEST_F(HeroCommandTest, HeroOrderStatePacketRoundTripsThroughClientPackPointer)
{
	BattleHeroOrderStateChanged outgoing;
	outgoing.battleID = BattleID(7);
	outgoing.side = BattleSide::ATTACKER;
	HeroOrderState state;
	state.command = HeroCommand::FEINT;
	state.issuedRound = 3;
	state.primaryTargetUnitId = 11;
	outgoing.state = state;
	outgoing.states = std::vector<HeroOrderState>{state};

	const CPackForClient & base = outgoing;
	auto polymorphic = CMemorySerializer::deepCopy(base);
	const auto * registered = dynamic_cast<const BattleHeroOrderStateChanged *>(polymorphic.get());
	ASSERT_NE(registered, nullptr);
	EXPECT_EQ(registered->battleID, outgoing.battleID);
	EXPECT_EQ(registered->side, outgoing.side);
	ASSERT_TRUE(registered->state);
	EXPECT_EQ(*registered->state, *outgoing.state);
}

TEST_F(HeroCommandTest, CreatureLocationSpellPacketPreservesUnitZeroAndLanding)
{
	ASSERT_NO_FATAL_FAILURE(prepareCommands());
	const auto * source = battle()->battleGetUnitByID(0);
	ASSERT_NE(source, nullptr);
	ASSERT_EQ(source->unitId(), 0u);
	const BattleHex landing(71);

	BattleAction action;
	action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER;
	action.spell = SpellID::TELEPORT;
	action.aimToHex(BattleHex(88)); // setTarget must discard this stale destination.
	action.setTarget(battle::Target{battle::Destination(source), battle::Destination(landing)});

	CMemorySerializer memory;
	memory.oser & action;
	BattleAction decoded;
	memory.iser & decoded;
	EXPECT_EQ(decoded.actionType, EActionType::HERO_SPELL);
	EXPECT_EQ(decoded.side, BattleSide::ATTACKER);
	EXPECT_EQ(decoded.spell, SpellID::TELEPORT);
	const auto target = decoded.getTarget(battle());
	ASSERT_EQ(target.size(), 2u);
	EXPECT_EQ(target[0].unitValue, source);
	EXPECT_EQ(target[0].hexValue, source->getPosition());
	EXPECT_EQ(target[1].unitValue, nullptr);
	EXPECT_EQ(target[1].hexValue, landing);
	EXPECT_FALSE(battle()->getHeroCommandUsed(BattleSide::ATTACKER));
}

TEST_F(HeroCommandTest, LegacyGameHasNoCommands)
{
	useCommands = false;
	prepareCommands();
	EXPECT_FALSE(battle()->battleUsesHeroCommands());
	EXPECT_FALSE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_TRUE(gameState()->getHeroCommandRules().isNull());
}

TEST_F(HeroCommandTest, PressTheAttackChangesDamageWithoutManaOrCreatureTurnAndStays)
{
	prepareCommands();
	auto * from = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * to = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);
	const auto active = battle()->getActiveStackID();
	const auto mana = attackerSideHero->getManaAvailable();
	const auto before = battle()->calculateDmgRange(BattleAttackInfo(from, to, 3, false)).damage.min;
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	const auto charged = battle()->calculateDmgRange(BattleAttackInfo(from, to, 3, false));
	EXPECT_GT(charged.damage.min, before);
	EXPECT_EQ(charged.attackerOrderCause, HeroCommand::PRESS_THE_ATTACK);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(battle()->getActiveStackID(), active);
	EXPECT_EQ(battle()->battleGetActiveOrder(BattleSide::ATTACKER), HeroCommand::PRESS_THE_ATTACK);
	EXPECT_FALSE(battle()->battleCanUseHeroCommand(BattleSide::ATTACKER, HeroCommand::HOLD_THE_LINE));
	advanceRound();
	EXPECT_EQ(battle()->battleGetActiveOrder(BattleSide::ATTACKER), HeroCommand::PRESS_THE_ATTACK);
	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(from, to, 3, false)).damage.min, charged.damage.min);
	EXPECT_TRUE(battle()->battleCanUseHeroCommand(BattleSide::ATTACKER, HeroCommand::HOLD_THE_LINE));
}

TEST_F(HeroCommandTest, HoldTheLineReducesRealIncomingPhysicalDamage)
{
	prepareCommands();
	auto * ours = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);
	const auto before = battle()->calculateDmgRange(BattleAttackInfo(enemy, ours, 0, false)).damage.min;
	const auto shotBefore = battle()->calculateDmgRange(BattleAttackInfo(enemy, ours, 0, true)).damage.min;
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	ASSERT_EQ(server.battleLogLines.size(), 1);
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("Hold the Line!"));
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("hold position"));
	const auto heldMelee = battle()->calculateDmgRange(BattleAttackInfo(enemy, ours, 0, false));
	EXPECT_LT(heldMelee.damage.min, before);
	EXPECT_EQ(heldMelee.defenderOrderCause, HeroCommand::HOLD_THE_LINE);
	// Hold the Line covers all physical creature damage, including missiles.
	EXPECT_LT(battle()->calculateDmgRange(BattleAttackInfo(enemy, ours, 0, true)).damage.min, shotBefore);
	BattleAttackInfo spellLike(enemy, ours, 0, false);
	spellLike.physicalDamage = false;
	EXPECT_EQ(battle()->calculateDmgRange(spellLike).defenderOrderCause, HeroCommand::NONE);
	const BattleAttackInfo ownBlow(ours, enemy, 0, false);
	EXPECT_NEAR(static_cast<double>(battle()->calculateDmgRange(ownBlow).damage.min), before * 0.9, 1.0)
		<< "Holding costs the army a tenth of its own damage";
	advanceRound();
	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(enemy, ours, 0, false)).damage.min, heldMelee.damage.min);
}

TEST_F(IronDisciplineTest, HoldTheLineCapturesHalfClampedPhysicalReductionAfterPriorSpell)
{
	prepareIronDiscipline(true, true);
	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 10, ChangeValueMode::ABSOLUTE);
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);

	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	const auto state = battle()->battleGetHeroOrderState(BattleSide::ATTACKER);
	ASSERT_TRUE(state);
	const int physicalReduction = heroCommands::coefficient(
		heroCommands::percentFormula(battle()->getHeroCommandRules(), HeroCommand::HOLD_THE_LINE), *attackerSideHero);
	ASSERT_EQ(physicalReduction, 20); // 10 fixed + 10 Defense at unranked Command.
	const int expectedBasisPoints = physicalReduction * newHorizonsIronDiscipline::BASIS_POINTS_PER_PHYSICAL_PERCENT;
	EXPECT_EQ(state->holdMagicalReductionBasisPoints, expectedBasisPoints);
	EXPECT_EQ(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), expectedBasisPoints);

	const BattleAttackInfo incoming(enemy, held, 0, false);
	const auto physicalWithPerk = battle()->calculateDmgRange(incoming).damage;
	auto & savedState = *battle()->getSide(BattleSide::ATTACKER).findOrder(HeroCommand::HOLD_THE_LINE);
	savedState.holdMagicalReductionBasisPoints = 0;
	const auto physicalWithoutMagicalComponent = battle()->calculateDmgRange(incoming).damage;
	EXPECT_EQ(physicalWithPerk.min, physicalWithoutMagicalComponent.min);
	EXPECT_EQ(physicalWithPerk.max, physicalWithoutMagicalComponent.max)
		<< "Iron Discipline changes only magical spell damage";
	savedState.holdMagicalReductionBasisPoints = static_cast<uint16_t>(expectedBasisPoints);

	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 0, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), expectedBasisPoints)
		<< "The public magical value remains the issue-time snapshot after hero changes";
}

TEST_F(IronDisciplineTest, HoldTheLineMagicalReductionNeedsAStackInItsPlace)
{
	prepareIronDiscipline();
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	ASSERT_GT(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), 0);

	auto * lateArrival = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(73), 100);
	EXPECT_EQ(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(lateArrival), 0);

	const BattleAttackInfo incoming(enemy, held, 0, false);
	const auto heldDamage = battle()->calculateDmgRange(incoming).damage.min;
	auto & order = *battle()->getSide(BattleSide::ATTACKER).findOrder(HeroCommand::HOLD_THE_LINE);
	order.holdBrokenUnitIds.push_back(held->unitId());
	EXPECT_EQ(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), 0);
	EXPECT_GT(battle()->calculateDmgRange(incoming).damage.min, heldDamage)
		<< "The shared recipient check also removes the physical Hold reduction after its anchor breaks";

	advanceRound();
	EXPECT_GT(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), 0)
		<< "Every stack takes its place anew when the round begins";
	EXPECT_GT(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(lateArrival), 0);
}

TEST_F(IronDisciplineTest, HypnosisSuspendsPhysicalAndMagicalHoldProtectionUntilControlReturns)
{
	prepareIronDiscipline();
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	const BattleAttackInfo incoming(enemy, held, 0, false);
	const auto protectedPhysicalDamage = battle()->calculateDmgRange(incoming).damage;
	const int protectedMagicalReduction = battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held);
	ASSERT_GT(protectedMagicalReduction, 0);

	auto control = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::HYPNOTIZED, BonusSource::OTHER, 1, BonusSourceID());
	held->addNewBonus(control);
	ASSERT_EQ(battle()->battleGetOwner(held), PlayerColor(1));
	EXPECT_EQ(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), 0);
	const auto controlledPhysicalDamage = battle()->calculateDmgRange(incoming).damage;
	EXPECT_GT(controlledPhysicalDamage.min, protectedPhysicalDamage.min);
	EXPECT_GT(controlledPhysicalDamage.max, protectedPhysicalDamage.max);

	held->removeBonus(control);
	ASSERT_EQ(battle()->battleGetOwner(held), PlayerColor(0));
	EXPECT_EQ(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), protectedMagicalReduction);
	const auto restoredPhysicalDamage = battle()->calculateDmgRange(incoming).damage;
	EXPECT_EQ(restoredPhysicalDamage.min, protectedPhysicalDamage.min);
	EXPECT_EQ(restoredPhysicalDamage.max, protectedPhysicalDamage.max);
}

TEST_F(IronDisciplineTest, NonHolderKeepsZeroSnapshotEvenIfPerkIsLearnedAfterIssuingHold)
{
	prepareIronDiscipline(false);
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	ASSERT_TRUE(battle()->battleGetHeroOrderState(BattleSide::ATTACKER));
	EXPECT_EQ(battle()->battleGetHeroOrderState(BattleSide::ATTACKER)->holdMagicalReductionBasisPoints, 0);

	attackerSideHero->applyPerkSelection({newHorizonsIronDiscipline::SKILL,
		newHorizonsIronDiscipline::PERK});
	ASSERT_TRUE(attackerSideHero->hasActivePerk(newHorizonsIronDiscipline::SKILL,
		newHorizonsIronDiscipline::PERK));
	EXPECT_EQ(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), 0)
		<< "Eligibility is captured when Hold is issued";
}

TEST_F(IronDisciplineTest, MagicalReductionStacksWithOrdinaryReductionAndMatchesAppliedSpellDamage)
{
	prepareIronDiscipline();
	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 2, ChangeValueMode::ABSOLUTE);
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	ASSERT_NE(enemy, nullptr);
	held->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SPELL_DAMAGE_REDUCTION, BonusSource::OTHER, 20, BonusSourceID(),
		BonusSubtypeID(SpellSchool::ANY)));

	const auto * spell = SpellID(SpellID::MAGIC_ARROW).toSpell();
	spells::BattleCast event(battle(), defenderSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&event);
	const auto savedStateBeforeForecast = battle()->battleGetHeroOrderState(BattleSide::ATTACKER);
	ASSERT_TRUE(savedStateBeforeForecast);
	auto & savedState = *battle()->getSide(BattleSide::ATTACKER).findOrder(HeroCommand::HOLD_THE_LINE);
	const int reductionBasisPoints = savedState.holdMagicalReductionBasisPoints;
	savedState.holdMagicalReductionBasisPoints = 0;
	EXPECT_EQ(mechanics->adjustRecipientDamage(held, 10000), 8000);
	savedState.holdMagicalReductionBasisPoints = reductionBasisPoints;
	const int64_t forecastDamage = mechanics->adjustEffectValue(held);
	// Iron Discipline adds half of Hold the Line!'s value as Magic Resistance.
	ASSERT_GT(reductionBasisPoints, 0);
	EXPECT_EQ(mechanics->adjustRecipientDamage(held, 10000), 8000 - reductionBasisPoints);
	EXPECT_EQ(battle()->battleGetHeroOrderState(BattleSide::ATTACKER), savedStateBeforeForecast)
		<< "Spell damage evaluation does not consume or mutate Hold state";

	const int64_t healthBefore = held->getAvailableHealth();
	ASSERT_TRUE(castOn(defenderSideHero, SpellID::MAGIC_ARROW, held));
	EXPECT_EQ(healthBefore - held->getAvailableHealth(), forecastDamage)
		<< "The authoritative cast and spell forecast use the shared adjustment";
}

TEST_F(IronDisciplineTest, HoldTheLineReducesScriptedFireShieldReflection)
{
	prepareIronDiscipline();
	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 2, ChangeValueMode::ABSOLUTE);
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * shielded = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 1000);
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	auto * lateArrival = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(72), 100);
	ASSERT_GT(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held), 0);
	ASSERT_EQ(battle()->battleGetHoldTheLineMagicalReductionBasisPoints(lateArrival), 0);
	blockRetaliation(held);
	blockRetaliation(lateArrival);
	forceMaximumDamage(held);
	forceMaximumDamage(lateArrival);
	attachCombatScript(shielded, "fireShield", 100);

	const int reductionBasisPoints = battle()->battleGetHoldTheLineMagicalReductionBasisPoints(held);
	const int64_t heldHealthBefore = held->getAvailableHealth();
	ASSERT_TRUE(attack(held, shielded->getPosition()));
	const int64_t protectedReflection = heldHealthBefore - held->getAvailableHealth();
	const int64_t lateHealthBefore = lateArrival->getAvailableHealth();
	ASSERT_TRUE(attack(lateArrival, shielded->getPosition()));
	const int64_t ordinaryReflection = lateHealthBefore - lateArrival->getAvailableHealth();
	ASSERT_GT(ordinaryReflection, 0);
	const int64_t expected = ordinaryReflection / 10000 * (10000 - reductionBasisPoints)
		+ ordinaryReflection % 10000 * (10000 - reductionBasisPoints) / 10000;
	EXPECT_EQ(protectedReflection, expected)
		<< "Lua Fire Shield reflection must use the same saved Iron Discipline reduction";
}

TEST_F(ShockAssaultTest, PressTheAttackWithShockAssaultIgnoresExactlyQuarterTargetDefense)
{
	prepareShockAssault(true);
	auto * from = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * to = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);

	const auto ordinary = battle()->calculateDmgRange(BattleAttackInfo(from, to, 0, false)).damage.min;
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	// Basic Offense already contributes 10%. Shock Assault leaves 15 Defense,
	// giving a further 25% attack/defense factor; Press the Attack adds its 10%.
	EXPECT_EQ(ordinary, 5500);
	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(from, to, 3, false)).damage.min, 7250);
}

TEST_F(ShockAssaultTest, ShockAssaultNeedsPressTheAttackAndThreeHexes)
{
	prepareShockAssault(true);
	auto * from = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * to = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);

	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(from, to, 3, false)).damage.min, 5500);
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(from, to, 2, false)).damage.min, 6000);
	// The stance is the attacker's: it does not empower the defender's blow, but its price
	// lets that blow through with a tenth more.
	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(to, from, 3, false)).damage.min, 5500);
}

TEST_F(ShockAssaultTest, ShockAssaultDoesNotChangeUnselectedOrRangedOrNonPhysicalDamage)
{
	prepareShockAssault(false);
	auto * from = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * to = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);

	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(from, to, 3, false)).damage.min, 6000);
}

TEST_F(ShockAssaultTest, ShockAssaultDoesNotApplyToRangedOrNonPhysicalDamage)
{
	prepareShockAssault(true);
	auto * from = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(72), 100);
	auto * to = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(73), 100);
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	BattleAttackInfo ranged(from, to, 3, true);
	BattleAttackInfo rangedFromPlace(from, to, 0, true);
	EXPECT_EQ(battle()->calculateDmgRange(ranged).damage.min,
		battle()->calculateDmgRange(rangedFromPlace).damage.min);
	BattleAttackInfo nonPhysical(from, to, 3, false);
	nonPhysical.physicalDamage = false;
	// Press the Attack itself is not a physical-only rule; only Shock Assault's
	// defense penetration is suppressed for this synthetic non-physical blow.
	EXPECT_EQ(battle()->calculateDmgRange(nonPhysical).damage.min, 6000);
}

TEST_F(ShockAssaultTest, ShockAssaultDoesNotApplyToCollateralDamage)
{
	prepareShockAssault(true);
	auto * from = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * to = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));

	BattleAttackInfo collateral(from, to, 3, false);
	collateral.secondaryAttack = true;
	EXPECT_EQ(battle()->calculateDmgRange(collateral).damage.min, 6000);
}

TEST_F(CounterchargeTest, CounterchargeAddsTwentyFivePointsOnlyToTheFirstStrike)
{
	prepareCountercharge(true);
	auto * braced = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(71), 100);
	const BattleAttackInfo ordinary(braced, target, 0, false);
	const auto normal = battle()->calculateDmgRange(ordinary);

	ASSERT_TRUE(issue(HeroCommand::STAND_READY, braced));
	const auto orderState = battle()->battleGetHeroOrderState(BattleSide::ATTACKER);
	ASSERT_TRUE(orderState);
	EXPECT_EQ(orderState->command, HeroCommand::STAND_READY);

	BattleAttackInfo braceStrike(braced, target, 0, false);
	braceStrike.bracePreemptive = true;
	const auto forecast = battle()->calculateDmgRange(braceStrike);
	EXPECT_EQ(forecast.damage.min, normal.damage.min * 85 / 100);
	EXPECT_EQ(forecast.damage.max, normal.damage.max * 85 / 100);

	const auto normalAfterOrder = battle()->calculateDmgRange(ordinary);
	EXPECT_EQ(normalAfterOrder.damage.min, normal.damage.min);
	EXPECT_EQ(normalAfterOrder.damage.max, normal.damage.max)
		<< "A normal attack does not inherit Countercharge";
}

TEST_F(CounterchargeTest, AnItemLiftsTheCapForCounterchargeToo)
{
	prepareCountercharge(true);
	const auto * braced = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::ORDER_DAMAGE, BonusSource::OTHER,
		10, BonusSourceID(), BonusSubtypeID(BonusCustomSubtype(static_cast<int32_t>(HeroCommand::STAND_READY)))));
	for(const auto & [defense, expected] : std::map<int, int>{{0, 95}, {8, 110}, {90, 110}})
	{
		attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, defense, ChangeValueMode::ABSOLUTE);
		const auto values = battle()->battleGetCommandValues(BattleSide::ATTACKER, HeroCommand::STAND_READY, braced->unitId());
		ASSERT_TRUE(values);
		EXPECT_EQ(values->percent, expected) << "Defense " << defense;
		EXPECT_EQ(values->cap, 110);
	}
}

TEST_F(CounterchargeTest, TheServersFirstStrikeUsesCounterchargeDamage)
{
	prepareCountercharge(true);
	auto * braced = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(93), 100);
	auto * mover = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(89), 1000);
	forceMaximumDamage(braced);
	blockRetaliation(braced);
	blockRetaliation(mover);
	const auto normalDamage = battle()->calculateDmgRange(BattleAttackInfo(braced, mover, 0, false)).damage.max;
	// Actual HP loss cannot witness an uncapped percentage on a lethal hit.
	ASSERT_GT(mover->getAvailableHealth(), normalDamage);
	ASSERT_TRUE(issue(HeroCommand::STAND_READY, braced));
	server.attacks.clear();

	battle()->activeStack = mover->unitId();
	const auto action = BattleAction::makeMeleeAttack(mover, braced, BattleHex(92), false);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1), action));
	const auto braceAttack = std::ranges::find_if(server.attacks, [braced](const BattleAttack & value)
	{
		return value.stackAttacking == braced->unitId();
	});
	ASSERT_NE(braceAttack, server.attacks.end());
	const auto hit = std::ranges::find(braceAttack->bsa, mover->unitId(), &BattleStackAttacked::stackAttacked);
	ASSERT_NE(hit, braceAttack->bsa.end());
	EXPECT_EQ(hit->damageAmount, normalDamage * 85 / 100)
		<< "The server's actual pre-emptive attack uses the same capped Countercharge percentage";
}

TEST_F(CounterchargeTest, UnselectedCounterchargeDoesNotEmpowerStandReady)
{
	prepareCountercharge(false);
	auto * braced = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(71), 100);
	const auto normal = battle()->calculateDmgRange(BattleAttackInfo(braced, target, 0, false));
	ASSERT_TRUE(issue(HeroCommand::STAND_READY, braced));
	BattleAttackInfo braceStrike(braced, target, 0, false);
	braceStrike.bracePreemptive = true;
	EXPECT_EQ(battle()->calculateDmgRange(braceStrike).damage.min, normal.damage.min * 60 / 100)
		<< "Basic Armorer without the selected Countercharge perk keeps the ordinary first strike";
}

TEST_F(CounterchargeTest, CounterchargeDoesNotBuffOtherPreemptiveStrikesOrOrdinaryRetaliations)
{
	prepareCountercharge(true);
	auto * braced = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(71), 100);
	const auto normal = battle()->calculateDmgRange(BattleAttackInfo(braced, target, 0, false));
	ASSERT_TRUE(issue(HeroCommand::STAND_READY, braced));

	BattleAttackInfo otherPreemptive(braced, target, 0, false);
	otherPreemptive.preemptiveDamagePercent = 50;
	EXPECT_EQ(battle()->calculateDmgRange(otherPreemptive).damage.min, normal.damage.min / 2)
		<< "The separate pre-emptive multiplier is not Stand Ready's first strike";

	BattleAttackInfo retaliation(braced, target, 0, false);
	retaliation.retaliation = true;
	EXPECT_EQ(battle()->calculateDmgRange(retaliation).damage.min, normal.damage.min)
		<< "Ordinary retaliation is not amplified by Countercharge";
}

TEST_F(CounterchargeTest, PerkSelectionSurvivesGameSaveAndLoad)
{
	startGame();
	const int decoded = SecondarySkill::decode("new-horizons:armorer");
	ASSERT_GE(decoded, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(decoded), MasteryLevel::BASIC,
		ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({"new-horizons:armorer", "new-horizons:armorer.countercharge"});
	ASSERT_TRUE(attackerSideHero->hasActivePerk("new-horizons:armorer", "new-horizons:armorer.countercharge"));

	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * restoredHero = restored->getHero(attackerSideHero->id);
	ASSERT_NE(restoredHero, nullptr);
	EXPECT_TRUE(restoredHero->hasActivePerk("new-horizons:armorer", "new-horizons:armorer.countercharge"));
	EXPECT_EQ(newHorizonsCombatSkills::standReadyPercent(60, 100, restoredHero), 85)
		<< "A restored Countercharge hero keeps the same shared first-strike result";
}

TEST_F(HeroCommandTest, SecondWindActivatesMovedStackWithDirectDamagePenalty)
{
	prepareCommands();
	auto * target = addStack(BattleSide::ATTACKER, creatureByName("angel"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("angel"), BattleHex(71), 100);
	target->movedThisRound = true;
	BattleAttackInfo attack(target, enemy, 0, false);
	const auto before = battle()->calculateDmgRange(attack).damage.min;
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::SECOND_WIND, target->unitId())));
	ASSERT_EQ(server.battleLogLines.size(), 1);
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("Second Wind! Target: Angels"));
	EXPECT_THAT(server.battleLogLines.front(), ::testing::HasSubstr("It acts once more this round at 40% damage"));
	const auto state = battle()->battleGetHeroOrderState(BattleSide::ATTACKER);
	ASSERT_TRUE(state);
	EXPECT_TRUE(state->secondWindActive);
	EXPECT_EQ(battle()->getActiveStackID(), target->unitId());
	const auto followUp = battle()->calculateDmgRange(attack);
	EXPECT_LT(followUp.damage.min, before);
	EXPECT_EQ(followUp.attackerOrderCause, HeroCommand::SECOND_WIND);
	EXPECT_EQ(battle()->calculateDmgRange(BattleAttackInfo(enemy, target, 0, false)).attackerOrderCause,
		HeroCommand::NONE);

	blockRetaliation(target);
	blockRetaliation(enemy);
	server.attacks.clear();
	server.battleLogLines.clear();
	const auto action = BattleAction::makeMeleeAttack(target, enemy, target->getPosition(), false);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	const auto resolvedAttack = std::ranges::find_if(server.attacks, [target](const BattleAttack & value)
	{
		return value.stackAttacking == target->unitId();
	});
	ASSERT_NE(resolvedAttack, server.attacks.end());
	const auto hit = std::ranges::find(resolvedAttack->bsa, enemy->unitId(), &BattleStackAttacked::stackAttacked);
	ASSERT_NE(hit, resolvedAttack->bsa.end());
	const auto causalLine = std::ranges::find_if(server.battleLogLines, [](const std::string & line)
	{
		return line.find("Second Wind") != std::string::npos;
	});
	ASSERT_NE(causalLine, server.battleLogLines.end()) << ::testing::PrintToString(server.battleLogLines);
	EXPECT_THAT(*causalLine, ::testing::HasSubstr("reduced-strength follow-up"));
	EXPECT_THAT(*causalLine, ::testing::HasSubstr(std::to_string(hit->damageAmount) + " damage"));
}

TEST_F(HeroCommandTest, LegacyDoctrineIdsAreNeverIssuableOrExposed)
{
	prepareCommands();
	for(const auto command : {HeroCommand::AGGRESSIVE, HeroCommand::DEFENSIVE})
	{
		EXPECT_FALSE(heroCommands::supportedByRules(battle()->getHeroCommandRules(), command));
		EXPECT_FALSE(issue(command));
	}
	EXPECT_EQ(battle()->battleGetActiveDoctrine(BattleSide::ATTACKER), HeroCommand::NONE);
	EXPECT_TRUE(battle()->battleActiveUnit()->getAllBonuses(Selector::sourceTypeSel(BonusSource::HERO_COMMAND))->empty());
	EXPECT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(battle()->battleGetActiveDoctrine(BattleSide::ATTACKER), HeroCommand::NONE);
}

TEST_F(HeroCommandTest, WrongSideTargetsAndInvalidIdentifierAreRejectedBeforeState)
{
	prepareCommands();
	const auto starts = server.startedActions.size();
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
		BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK)));
	EXPECT_FALSE(issue(static_cast<HeroCommand>(127)));
	auto malformed = BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK);
	malformed.aimToUnit(battle()->battleActiveUnit());
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), malformed));
	EXPECT_EQ(server.startedActions.size(), starts);
	EXPECT_FALSE(battle()->getHeroCommandUsed(BattleSide::ATTACKER));
	EXPECT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
}

class HeroActionBudgetTest : public HeroCommandFixture, public ::testing::WithParamInterface<std::tuple<int, int>>
{
protected:
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, historicalHasteMagicRules());
	}
};

TEST_P(HeroActionBudgetTest, EverySecondSpellOrderCombinationIsRejected)
{
	prepareCommands(true);
	const auto [first, second] = GetParam();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), heroAction(first)));
	const auto mana = attackerSideHero->getManaAvailable();
	const auto starts = server.startedActions.size();
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), heroAction(second)));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(server.startedActions.size(), starts);
	advanceRound();
	EXPECT_TRUE(battle()->battleCanUseHeroCommand(BattleSide::ATTACKER, HeroCommand::SPREAD_OUT));
}

INSTANTIATE_TEST_SUITE_P(AllNine, HeroActionBudgetTest,
	::testing::Combine(::testing::Values(0, 1, 2), ::testing::Values(0, 1, 2)));

TEST_F(HeroCommandTest, BattleSideAndActionRoundTripAndOldSideDefaults)
{
	prepareCommands();
	CMemorySerializer memory;
	SideInBattle source(gameState().get());
	source = battle()->getSide(BattleSide::ATTACKER);
	source.heroCommandUsed = true;
	source.activeDoctrine = HeroCommand::AGGRESSIVE;
	auto action = BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::DEFENSIVE);
	memory.oser & source;
	memory.oser & action;
	SideInBattle restored(gameState().get());
	BattleAction decoded;
	memory.iser & restored;
	memory.iser & decoded;
	EXPECT_TRUE(restored.heroCommandUsed);
	EXPECT_EQ(restored.activeDoctrine, HeroCommand::NONE);
	EXPECT_EQ(decoded.command, HeroCommand::DEFENSIVE);
	EXPECT_EQ(decoded.actionType, EActionType::HERO_COMMAND);

	CMemorySerializer legacy;
	legacy.oser.version = ESerializationVersion::TOWN_CUSTOM_INITIAL_GARRISON;
	legacy.iser.version = ESerializationVersion::TOWN_CUSTOM_INITIAL_GARRISON;
	SideInBattle old(gameState().get());
	legacy.oser & old;
	legacy.iser & restored;
	EXPECT_FALSE(restored.heroCommandUsed);
	EXPECT_EQ(restored.activeDoctrine, HeroCommand::NONE);
	EXPECT_EQ(restored.activeOrder, HeroCommand::NONE);
}

TEST_F(HeroCommandTest, LegacyAdvanceIdentitySurvivesSideDecodeUntilBattleNormalization)
{
	prepareCommands();
	SideInBattle source(gameState().get());
	source = battle()->getSide(BattleSide::ATTACKER);
	source.heroCommandUsed = true;
	source.activeOrder = HeroCommand::ADVANCE;
	// This fixture represents a pre-ledger side, not a lossy downgrade of an
	// active modern battle. Modern allowance downgrade rejection is tested separately.
	source.heroActionAllowances = {};
	ASSERT_TRUE(source.leadershipComposition.captured);
	source.leadershipComposition = {};
	source.initialArmyValue.reset();
	source.initialArmyIsWandering = false;

	CMemorySerializer memory;
	memory.oser.version = ESerializationVersion::HERO_COMMANDS;
	memory.iser.version = ESerializationVersion::HERO_COMMANDS;
	memory.oser & source;
	SideInBattle restored(gameState().get());
	memory.iser & restored;

	EXPECT_TRUE(restored.heroCommandUsed);
	EXPECT_EQ(restored.activeDoctrine, HeroCommand::NONE);
	EXPECT_EQ(restored.activeOrder, HeroCommand::ADVANCE);
}

TEST_F(HeroCommandTest, PerGameRulesSnapshotRoundTripsAndRefuseLossyLegacyWrites)
{
	startGame();
	ASSERT_EQ(gameState()->getHeroCommandRules()["rulesetVersion"].Integer(), heroCommands::CURRENT_RULESET_VERSION);
	CMemorySerializer current;
	ASSERT_NO_THROW(current.oser & *gameState());
	CGameState restored;
	current.iser.cb = &restored;
	ASSERT_NO_THROW(current.iser & restored);
	EXPECT_EQ(restored.getHeroCommandRules(), gameState()->getHeroCommandRules());

	CMemorySerializer legacy;
	legacy.oser.version = ESerializationVersion::TOWN_CUSTOM_INITIAL_GARRISON;
	EXPECT_THROW(legacy.oser & *gameState(), std::runtime_error);
}

TEST(HeroCommandRulesTest, NamedSettingsArrayLoadsRealContent)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	GameSettings settings;
	JsonNode files;
	files.Vector().emplace_back("config/newHorizonsCombat");
	files.setModScope(ModScope::scopeBuiltin());
	settings.loadBase(files);
	const auto & rules = settings.getValue(EGameSettings::COMBAT_HERO_COMMANDS);
	EXPECT_EQ(rules["rulesetVersion"].Integer(), heroCommands::CURRENT_RULESET_VERSION);
	EXPECT_NO_THROW(heroCommands::validateRules(rules));
}

TEST(HeroCommandRulesTest, FormulaIsCoefficientBasedAndUnknownRulesFailClosed)
{
	const JsonNode file(JsonPath::builtin("config/newHorizonsCombat"));
	auto rules = file["combat"]["heroCommands"];
	EXPECT_EQ(heroCommands::coefficient(heroCommands::percentFormula(rules, HeroCommand::PRESS_THE_ATTACK), 20, 0), 30);
	rules["rulesetVersion"].Integer() = 2;
	EXPECT_THROW(heroCommands::validateRules(rules), std::runtime_error);
}
