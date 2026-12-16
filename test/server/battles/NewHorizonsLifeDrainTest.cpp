/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "NewHorizonsLifeDrainFixture.h"
#include "../../../lib/spells/MirrorScales.h"

TEST_F(NewHorizonsLifeDrainTest, CanonicalDamageAndHealingUseActualInflictedHealth)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	spells::BattleCast spellCast(battle(), attackerSideHero, spells::Mode::HERO, lifeDrainSpell().toSpell());
	EXPECT_FALSE(attackerSideHero->hasActivePerk(shadowMagicSkillId, bloodDrinkerPerkId));
	EXPECT_EQ(lifeDrainSpell().toSpell()->battleMechanics(&spellCast)->getEffectValue(), 205);
	ASSERT_GT(friendly->getMaxHealth(), 150);
	injure(friendly, 150);
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto allyBefore = friendly->getAvailableHealth();
	const auto countBefore = friendly->getCount();
	const auto manaBefore = attackerSideHero->getManaAvailable();
	spells::Target targetPair;
	targetPair.emplace_back(enemy, enemy->getPosition());
	targetPair.emplace_back(friendly, friendly->getPosition());
	spells::detail::ProblemImpl problem;
	auto mechanics = lifeDrainSpell().toSpell()->battleMechanics(&spellCast);
	const bool available = mechanics->canBeCast(problem);
	std::vector<std::string> problems;
	problem.getAll(problems);
	EXPECT_TRUE(available) << ::testing::PrintToString(problems);
	EXPECT_TRUE(mechanics->isReceptive(enemy));
	EXPECT_TRUE(mechanics->isReceptive(friendly));
	EXPECT_TRUE(mechanics->canBeCastAt(targetPair, problem));
	EXPECT_EQ(mechanics->getAffectedStacks(targetPair).size(), 2);

	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_EQ(enemyBefore - enemy->getAvailableHealth(), 205);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, 123);
	EXPECT_EQ(friendly->getCount(), countBefore);
	EXPECT_EQ(manaBefore - attackerSideHero->getManaAvailable(), 5);
	EXPECT_TRUE(std::ranges::any_of(server.battleLogLines, [](const std::string & line)
	{
		return line.find("Life Drain restores 123") != std::string::npos;
	})) << ::testing::PrintToString(server.battleLogLines);
}

TEST_F(NewHorizonsLifeDrainTest, BasicShadowMagicUnselectedBloodDrinkerKeepsSixtyPercentHealing)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:angel", 1000, MasteryLevel::BASIC));
	EXPECT_FALSE(attackerSideHero->hasActivePerk(shadowMagicSkillId, bloodDrinkerPerkId));
	spells::BattleCast spellCast(battle(), attackerSideHero, spells::Mode::HERO, lifeDrainSpell().toSpell());
	EXPECT_EQ(lifeDrainSpell().toSpell()->battleMechanics(&spellCast)->getEffectValue(), 232);
	const auto manaBeforePreview = attackerSideHero->getManaAvailable();
	const auto row = newHorizonsMagic::spellEffectPreview(*attackerSideHero, *lifeDrainSpell().toSpell(), battle());
	ASSERT_TRUE(row.primary);
	ASSERT_TRUE(row.secondary);
	EXPECT_EQ(row.labelKey, "new-horizons.spellbook.effect.lifeDrain");
	EXPECT_EQ(row.primary->value, 232);
	EXPECT_EQ(row.secondary->value, 60);
	EXPECT_EQ(row.secondary->scale, 1);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBeforePreview);
	injure(friendly, 150);
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	const auto actualDamage = enemyBefore - enemy->getAvailableHealth();
	EXPECT_EQ(actualDamage, 232);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, actualDamage * 60 / 100);
}

TEST_F(NewHorizonsLifeDrainTest, AcceptedBasicBloodDrinkerRaisesHealingToSeventyFivePercent)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:angel", 1000, MasteryLevel::BASIC, true));
	ASSERT_TRUE(attackerSideHero->hasActivePerk(shadowMagicSkillId, bloodDrinkerPerkId));
	spells::BattleCast spellCast(battle(), attackerSideHero, spells::Mode::HERO, lifeDrainSpell().toSpell());
	EXPECT_EQ(lifeDrainSpell().toSpell()->battleMechanics(&spellCast)->getEffectValue(), 232)
		<< "Basic Shadow Magic's 115% coefficient is shared with the unselected comparison";
	const auto manaBeforePreview = attackerSideHero->getManaAvailable();
	const auto row = newHorizonsMagic::spellEffectPreview(*attackerSideHero, *lifeDrainSpell().toSpell(), battle());
	ASSERT_TRUE(row.primary);
	ASSERT_TRUE(row.secondary);
	EXPECT_EQ(row.labelKey, "new-horizons.spellbook.effect.lifeDrain");
	EXPECT_EQ(row.primary->value, 232);
	EXPECT_EQ(row.secondary->value, 75);
	EXPECT_EQ(row.secondary->scale, 1);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBeforePreview);
	injure(friendly, 180);
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	const auto actualDamage = enemyBefore - enemy->getAvailableHealth();
	EXPECT_EQ(actualDamage, 232);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, actualDamage * 75 / 100);
}

TEST_F(NewHorizonsLifeDrainTest, ExactEnemyThenFriendPairIsValidatedBeforeSpendingMana)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto manaBefore = attackerSideHero->getManaAvailable();
	const auto actionsBefore = server.startedActions.size();
	const auto healthBefore = enemy->getAvailableHealth();

	EXPECT_FALSE(cast(enemy, nullptr));
	EXPECT_FALSE(cast(friendly, enemy));
	EXPECT_FALSE(cast(enemy, otherEnemy));
	EXPECT_FALSE(cast(friendly, friendly));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), manaBefore);
	EXPECT_EQ(server.startedActions.size(), actionsBefore);
	EXPECT_EQ(enemy->getAvailableHealth(), healthBefore);
	EXPECT_TRUE(server.castsOf(lifeDrainSpell()).empty());
}

TEST_F(NewHorizonsLifeDrainTest, AFullHealthAllyIsStillALegalRecipient)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_EQ(enemyBefore - enemy->getAvailableHealth(), 205);
	EXPECT_EQ(friendly->getAvailableHealth(), allyBefore);
}

TEST_F(NewHorizonsLifeDrainTest, HealingPoolRepairsWoundsThenRestoresOriginalCasualty)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto maxHealth = friendly->getMaxHealth();
	injure(friendly, maxHealth + 20);
	ASSERT_EQ(friendly->getCount(), 1);
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_EQ(friendly->getCount(), 2);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, 123);
}

TEST_F(NewHorizonsLifeDrainTest, OverkillCannotBeConvertedIntoExtraHealing)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:angel", 1));
	injure(friendly, 150);
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	const auto actualDamage = enemyBefore - enemy->getAvailableHealth();
	EXPECT_LT(actualDamage, 205);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, actualDamage * 60 / 100);
}

TEST_F(NewHorizonsLifeDrainTest, DamageReductionAlsoReducesDependentHealing)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	enemy->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SPELL_DAMAGE_REDUCTION, BonusSource::OTHER, 50, BonusSourceID(),
		BonusSubtypeID(SpellSchool::ANY)));
	injure(friendly, 150);
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	const auto actualDamage = enemyBefore - enemy->getAvailableHealth();
	EXPECT_LT(actualDamage, 205);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, actualDamage * 60 / 100);
}

TEST_F(NewHorizonsLifeDrainTest, UndeadFriendlyStacksCanReceiveHealing)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:skeleton"));
	// Native grass gives both enemy Pikemen Initiative5; the Skeleton has4.
	// Let their ordinary activations finish before the attacker's Hero Action.
	const auto roundBefore = battle()->getRound();
	std::set<uint32_t> defended;
	for(int step = 0; step < 2; ++step)
	{
		const auto * defender = battle()->battleActiveUnit();
		ASSERT_TRUE(defender == enemy || defender == otherEnemy);
		ASSERT_TRUE(defended.insert(defender->unitId()).second);
		ASSERT_EQ(battle()->battleGetActionController(defender), PlayerColor(1));
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
			BattleAction::makeDefend(defender)));
	}
	ASSERT_EQ(battle()->getRound(), roundBefore);
	ASSERT_EQ(battle()->battleActiveUnit(), friendly);
	injure(friendly, 1);
	const auto countBefore = friendly->getCount();
	const auto allyBefore = friendly->getAvailableHealth();
	const auto * active = battle()->battleActiveUnit();
	ASSERT_NE(active, nullptr);
	SCOPED_TRACE(::testing::Message() << "round=" << battle()->getRound()
		<< " active=" << active->unitId()
		<< " controller=" << ::testing::PrintToString(battle()->battleGetActionController(active))
		<< " friendlyInitiative=" << friendly->getInitiative()
		<< " enemyInitiative=" << enemy->getInitiative()
		<< " friendlyResistance=" << friendly->magicResistance()
		<< " enemyResistance=" << enemy->magicResistance());
	ASSERT_TRUE(friendly->hasBonusOfType(BonusType::UNDEAD));
	ASSERT_EQ(friendly->getCount(), 2);
	ASSERT_TRUE(friendly->alive());
	ASSERT_TRUE(friendly->isValidTarget(false));
	ASSERT_TRUE(newHorizonsMagic::spellAllowedBySavedRoster(battle()->getMagicRules(), lifeDrainSpell()));
	const auto rngBeforeProbe = mirrorRandomizerBytes(*gameHandler->randomizer);
	spells::BattleCast spellCast(battle(), attackerSideHero, spells::Mode::HERO, lifeDrainSpell().toSpell());
	auto mechanics = lifeDrainSpell().toSpell()->battleMechanics(&spellCast);
	spells::Target pair{spells::Destination(enemy), spells::Destination(friendly)};
	spells::detail::ProblemImpl problem;
	const bool canCast = mechanics->canBeCast(problem);
	const bool canTarget = mechanics->canBeCastAt(pair, problem);
	std::vector<std::string> problems;
	problem.getAll(problems);
	EXPECT_TRUE(mechanics->isReceptive(enemy));
	EXPECT_TRUE(mechanics->isReceptive(friendly));
	EXPECT_TRUE(canCast) << ::testing::PrintToString(problems);
	EXPECT_TRUE(canTarget) << ::testing::PrintToString(problems);
	EXPECT_EQ(mirrorRandomizerBytes(*gameHandler->randomizer), rngBeforeProbe);
	ASSERT_EQ(battle()->battleGetActionController(active), PlayerColor(0));
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_EQ(friendly->getCount(), countBefore);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, 1);
}

TEST_F(NewHorizonsLifeDrainTest, BloodDrinkerUsesOnlyActualDamageAfterOverkill)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:angel", 1, MasteryLevel::BASIC, true));
	injure(friendly, 150);
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	const auto actualDamage = enemyBefore - enemy->getAvailableHealth();
	EXPECT_GT(actualDamage, 0);
	EXPECT_LT(actualDamage, 232);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, actualDamage * 75 / 100);
}

TEST_F(NewHorizonsLifeDrainTest, BloodDrinkerUsesDamageAfterMagicalReduction)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:angel", 1000, MasteryLevel::BASIC, true));
	enemy->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SPELL_DAMAGE_REDUCTION, BonusSource::OTHER, 50, BonusSourceID(),
		BonusSubtypeID(SpellSchool::ANY)));
	injure(friendly, 180);
	const auto enemyBefore = enemy->getAvailableHealth();
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	const auto actualDamage = enemyBefore - enemy->getAvailableHealth();
	EXPECT_GT(actualDamage, 0);
	EXPECT_LT(actualDamage, 232);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, actualDamage * 75 / 100);
}

TEST_F(NewHorizonsLifeDrainTest, BloodDrinkerPoolPermanentlyRestoresOriginalCasualty)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:angel", 1000, MasteryLevel::BASIC, true));
	const auto maxHealth = friendly->getMaxHealth();
	injure(friendly, maxHealth + 20);
	ASSERT_EQ(friendly->getCount(), 1);
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_EQ(friendly->getCount(), 2);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, 174);
}

TEST_F(NewHorizonsLifeDrainTest, NonLivingFriendlyStacksCanReceiveHealing)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:stoneGargoyle"));
	injure(friendly, 1);
	const auto countBefore = friendly->getCount();
	const auto allyBefore = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_EQ(friendly->getCount(), countBefore);
	EXPECT_EQ(friendly->getAvailableHealth() - allyBefore, 1);
}

// Provisional desired resolution; these tests do not themselves amend accepted canon.
TEST_F(NewHorizonsLifeDrainTest, MirrorCharacterizationOrdinaryOrderedPairControl)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({}));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorResolutionRedirectPreservesOrderedDamageHealingPair)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.mirror = true}));
}

TEST_F(NewHorizonsLifeDrainTest, ReciprocalMirrorRedirectsLifeDrainOnlyOnce)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.mirror = true, .reciprocalMirror = true}));
}

// Under the Resistance rules Mirror Scales turn a spell only onto an eligible
// enemy stack; with none, nothing is turned and the drain lands as aimed.
TEST_F(NewHorizonsLifeDrainTest, MirrorScalesWithoutAnEligibleEnemyLetTheDrainLand)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	injure(friendly, 150);
	friendly->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SIEGE_WEAPON, BonusSource::OTHER, 1, BonusSourceID()));
	enemy->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::MAGIC_MIRROR, BonusSource::OTHER, 100, BonusSourceID()));
	spells::BattleCast parameters(battle(), attackerSideHero, spells::Mode::HERO, lifeDrainSpell().toSpell());
	ASSERT_TRUE(lifeDrainSpell().toSpell()->battleMechanics(&parameters)->canBeCastAt(
		{spells::Destination(enemy), spells::Destination(friendly)}));
	const auto before = mirrorRecipientSnapshot(*battle());
	const auto mana = attackerSideHero->getManaAvailable();
	const auto casts = server.castsOf(lifeDrainSpell()).size();
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_NE(mirrorRecipientSnapshot(*battle()), before);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana - 5);
	const auto completed = server.castsOf(lifeDrainSpell());
	ASSERT_EQ(completed.size(), casts + 1);
	EXPECT_TRUE(completed.back().announcement.reflectedCres.empty());
	EXPECT_FALSE(completed.back().announcement.affectedCres.empty());
	EXPECT_EQ(completed.back().announcement.paidHeroManaCost, 5);
	EXPECT_TRUE(newHorizonsMirrorScales::ready(*enemy));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorCharacterizationSeventyFivePercentResistanceRejectsDamageAndDependentHeal)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.originalResistance = true}));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorCharacterizationSeventyFivePercentResistanceCanFailAndHeal)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.originalResistance = false}));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorCharacterizationFriendlySeventyFivePercentResistanceDoesNotRejectHealing)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.friendlyResistance = true}));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorResolutionRedirectedSeventyFivePercentResistanceRejectsBothLegs)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.mirror = true, .redirectedResistance = true}));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorResolutionRedirectedSeventyFivePercentResistanceCanFailAndHeal)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.mirror = true, .redirectedResistance = false}));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorResolutionUsesOriginBloodDrinkerForExistingWounds)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.mirror = true, .bloodDrinker = true}));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorResolutionHypnotizeUsesEffectiveAllegianceForBothLegs)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.mirror = true, .hypnotizedLegs = true}));
}

TEST_F(NewHorizonsLifeDrainTest, MirrorResolutionPuppetControlsActionsWithoutChangingAllegiance)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.mirror = true, .puppetDamageTarget = true}));
}

TEST_F(NewHorizonsLifeDrainTest, CompoundNoMirrorHypnotizedTargetRetainsHostileResistance)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.originalResistance = true, .hypnotizedLegs = true}));
}

TEST_F(NewHorizonsLifeDrainTest, CompoundNoMirrorPuppetTargetRetainsHostileResistance)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.originalResistance = true, .puppetDamageTarget = true}));
}

TEST_F(NewHorizonsLifeDrainTest, ReflectedCompoundInheritsTriggeredDamageLuckAndRefundsOnlyOriginalPayment)
{
	ASSERT_NO_FATAL_FAILURE(verifyDesiredMirrorCase({.mirror = true, .triggeredHeroLuck = true}));
}

TEST_F(NewHorizonsLifeDrainTest, HealthyTopCreatureWithCasualtyReceivesPermanentTransfer)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	injure(friendly, friendly->getMaxHealth());
	ASSERT_EQ(friendly->getCount(), 1);
	ASSERT_EQ(friendly->getSurvivingMissingHealth(), 0);
	const auto before = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_EQ(friendly->getAvailableHealth() - before, 123);
	EXPECT_EQ(friendly->getCount(), 2);
	EXPECT_EQ(friendly->getKilled(), 0);
}

TEST_F(NewHorizonsLifeDrainTest, DestroyedFriendlyRecipientRemainsIneligibleWithoutSpendingMana)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	injure(friendly, friendly->getAvailableHealth());
	ASSERT_FALSE(friendly->alive());
	const auto mana = attackerSideHero->getManaAvailable();
	const auto enemyHealth = enemy->getAvailableHealth();
	EXPECT_FALSE(cast(enemy, friendly));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(enemy->getAvailableHealth(), enemyHealth);
}

TEST_F(NewHorizonsLifeDrainTest, SummonedFriendlyRecipientReceivesWoundHealingWithoutRecruitment)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	friendly = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(3, 3), 2);
	ASSERT_NE(friendly, nullptr);
	ASSERT_TRUE(friendly->isSummoned());
	friendly->summoned = true;
	injure(friendly, friendly->getMaxHealth() + 20);
	ASSERT_EQ(friendly->getCount(), 1);
	const auto before = friendly->getAvailableHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_EQ(friendly->getAvailableHealth() - before, 20);
	EXPECT_EQ(friendly->getCount(), 1);
}
