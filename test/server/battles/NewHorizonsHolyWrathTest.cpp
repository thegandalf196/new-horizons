/*
 * NewHorizonsHolyWrathTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in the main folder
 */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../spells/HistoricalCrusadeRules.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/BattleSpellMechanics.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/spells/NewHorizonsSpellAvailability.h"

namespace newHorizonsHolyWrathTest
{

namespace
{
constexpr auto holyWrathKey = "new-horizons:holyWrath";

SpellID holyWrathSpell()
{
	return SpellID(SpellID::decode(holyWrathKey));
}

JsonNode savedMagicRules(int version)
{
	auto rules = version == newHorizonsMagic::RULESET_VERSION
		? historicalMagicV1Rules()
		: historicalCrusadeRules(JsonNode(JsonPath::builtin("config/newHorizonsMagic")), version);
	std::erase_if(rules["spells"].Struct(), [version](const auto & row)
	{
		return row.first == holyWrathKey || (version == newHorizonsMagic::RULESET_VERSION
			&& row.first.starts_with(GameConstants::NEW_HORIZONS_MOD_SCOPE + ':'));
	});
	rules.setOverrideFlag(true);
	return rules;
}
}

class NewHorizonsHolyWrathTest : public HeroCommandFixture
{
protected:
	int magicRulesVersion = newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION;
	CStack * target = nullptr;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires separate native curated preset";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		if(magicRulesVersion != newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION)
		{
			rules = savedMagicRules(magicRulesVersion);
			JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
			heroes["startingSkills"].Struct().erase("startingBookReplacements");
			heroes.setOverrideFlag(true);
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroes);
		}
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	void prepare(int spellPower = 120, const std::string & targetCreature = "core:pikeman",
		int32_t targetCount = 1000, BattleSide targetSide = BattleSide::DEFENDER)
	{
		startGame();
		giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
		const auto spell = holyWrathSpell();
		ASSERT_NE(spell, SpellID::NONE);
		attackerSideHero->addSpellToSpellbook(spell);
		setSpellPowerRating(attackerSideHero, spellPower);
		attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 10, ChangeValueMode::ABSOLUTE);
		setTestSpellPointTotal(attackerSideHero, 1000);

		startBattle();
		removeDeployedUnits();
		addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(3, 5), 1);
		if(targetSide == BattleSide::ATTACKER)
		{
			target = addStack(BattleSide::ATTACKER, creatureByName(targetCreature), BattleHex(5, 5), targetCount);
			addStack(BattleSide::DEFENDER, creatureByName("core:peasant"), BattleHex(12, 5), 1);
		}
		else
			target = addStack(BattleSide::DEFENDER, creatureByName(targetCreature), BattleHex(12, 5), targetCount);
		beginCombat();
		ASSERT_NE(target, nullptr);
	}

	void removeDeployedUnits()
	{
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
	}

	BattleAction holyWrathAction(const CStack * unit) const
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = holyWrathSpell();
		action.aimToUnit(unit);
		return action;
	}
};

TEST_F(NewHorizonsHolyWrathTest, CanonicalRosterAndSchoolRankUseTheFortyPlusFortyTimesSpellPowerFormula)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto spellId = holyWrathSpell();
	const auto * spell = spellId.toSpell();
	ASSERT_NE(spell, nullptr);
	ASSERT_TRUE(newHorizonsMagic::spellAllowedBySavedRoster(attackerSideHero->getMagicRules(), spellId));
	EXPECT_EQ(newHorizonsMagic::spellCost(attackerSideHero->getMagicRules(), spellId, MasteryLevel::NONE), 6);
	ASSERT_EQ(attackerSideHero->getEffectPowerDivisor(spell), 10);

	const auto lightMagic = SecondarySkill(SecondarySkill::decode("new-horizons:lightMagic"));
	ASSERT_TRUE(lightMagic.hasValue());
	const std::array<int64_t, 4> expectedDamage{280, 316, 352, 388};
	const std::array<int, 4> expectedCoefficient{100, 115, 130, 145};
	for(size_t rank = 0; rank < expectedDamage.size(); ++rank)
	{
		attackerSideHero->setSecSkillLevel(lightMagic, static_cast<MasteryLevel::Type>(rank), ChangeValueMode::ABSOLUTE);
		spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, spell);
		const auto mechanics = spell->battleMechanics(&cast);
		EXPECT_EQ(newHorizonsMagic::spellPowerCoefficientPercent(
			battle()->getMagicRules(), attackerSideHero, spellId), expectedCoefficient[rank]);
		EXPECT_EQ(mechanics->getEffectValue(), expectedDamage[rank])
			<< "School rank scales only the Spell Power coefficient; the 40 damage base remains fixed";
		EXPECT_EQ(mechanics->adjustEffectValue(target), expectedDamage[rank]);
	}

	const auto description = newHorizonsMagic::spellDescriptionForHero(
		attackerSideHero, spell, MasteryLevel::EXPERT);
	EXPECT_NE(description.find("40 + 40 x displayed Spell Power"), std::string::npos);
	EXPECT_NE(description.find("Undead"), std::string::npos);
	EXPECT_NE(description.find("base faction is Inferno"), std::string::npos);
	EXPECT_NE(description.find("Expert School: 145% of normal damage from Spell Power."), std::string::npos);
}

TEST_F(NewHorizonsHolyWrathTest, AuthoritativeCastDamagesOrdinaryEnemyAndSpendsSixMana)
{
	ASSERT_NO_FATAL_FAILURE(prepare(120, "core:pikeman", 1000));
	const auto beforeHealth = target->getAvailableHealth();
	const auto beforeMana = attackerSideHero->getManaAvailable();

	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), holyWrathAction(target)));
	EXPECT_EQ(beforeHealth - target->getAvailableHealth(), 280);
	EXPECT_EQ(beforeMana - attackerSideHero->getManaAvailable(), 6);
	ASSERT_EQ(server.castsOf(holyWrathSpell()).size(), 1u);
	EXPECT_EQ(server.castsOf(holyWrathSpell()).front().damage, 280);
}

TEST_F(NewHorizonsHolyWrathTest, AuthoritativeCastDealsOneHundredFiftyPercentToUndead)
{
	ASSERT_NO_FATAL_FAILURE(prepare(120, "core:skeleton", 1000));
	const auto undeadBefore = target->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), holyWrathAction(target)));
	EXPECT_EQ(undeadBefore - target->getAvailableHealth(), 420);
}

TEST_F(NewHorizonsHolyWrathTest, FinalDamageBonusIsAppliedBeforeDamageReceivedCap)
{
	ASSERT_NO_FATAL_FAILURE(prepare(120, "core:pikeman", 1000));
	target->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::UNDEAD, BonusSource::OTHER, 1, BonusSourceID()));
	target->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::DAMAGE_RECEIVED_CAP, BonusSource::OTHER, 50, BonusSourceID()));
	ASSERT_EQ(target->getMaxHealth(), 10);
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, holyWrathSpell().toSpell());
	EXPECT_EQ(holyWrathSpell().toSpell()->battleMechanics(&cast)->adjustEffectValue(target), 5);

	const auto beforeHealth = target->getAvailableHealth();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), holyWrathAction(target)));
	EXPECT_EQ(beforeHealth - target->getAvailableHealth(), 5)
		<< "The 50% damage cap on a 10-HP creature must apply after Holy Wrath's 150% multiplier";
}

TEST_F(NewHorizonsHolyWrathTest, CreatureWithBothQualifyingTraitsReceivesOneMultiplier)
{
	ASSERT_NO_FATAL_FAILURE(prepare(120, "core:imp", 1000));
	ASSERT_EQ(target->getFactionID(), FactionID::INFERNO);
	target->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::UNDEAD, BonusSource::OTHER, 1, BonusSourceID()));
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, holyWrathSpell().toSpell());
	EXPECT_EQ(holyWrathSpell().toSpell()->battleMechanics(&cast)->adjustEffectValue(target), 420);
}

TEST_F(NewHorizonsHolyWrathTest, InfernoBaseFactionReceivesBonusAndOddDamageRoundsDownAfterResistance)
{
	ASSERT_NO_FATAL_FAILURE(prepare(120, "core:imp", 1000));
	ASSERT_EQ(target->getFactionID(), FactionID::INFERNO);
	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, holyWrathSpell().toSpell());
	EXPECT_EQ(holyWrathSpell().toSpell()->battleMechanics(&cast)->adjustEffectValue(target), 420);

	// Basic Light and Basic Spellcraft at Spell Power 3 give 40 + floor(120 * 1.15 * 1.1) = 191.
	// Mitigation first gives floor(191 / 2) = 95, then floor(95 * 1.5) = 142.
	// Reversing that order would give floor(floor(191 * 1.5) / 2) = 143.
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 3, ChangeValueMode::ABSOLUTE);
	const auto lightMagic = SecondarySkill(SecondarySkill::decode("new-horizons:lightMagic"));
	attackerSideHero->setSecSkillLevel(lightMagic, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(attackerSideHero->getSecSkillLevel(lightMagic), MasteryLevel::BASIC);
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:spellcraft")),
		MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	target->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SPELL_DAMAGE_REDUCTION, BonusSource::OTHER, 50, BonusSourceID(),
		BonusSubtypeID(SpellSchool::ANY)));
	spells::BattleCast resisted(battle(), attackerSideHero, spells::Mode::HERO, holyWrathSpell().toSpell());
	const auto mechanics = holyWrathSpell().toSpell()->battleMechanics(&resisted);
	ASSERT_EQ(mechanics->getEffectPower(), 60);
	ASSERT_EQ(mechanics->getEffectPowerDivisor(), 10);
	ASSERT_EQ(mechanics->getSpellPowerCoefficientBasisPoints(), 12650);
	EXPECT_EQ(mechanics->getEffectValue(), 191);
	// The Resistance rules round once, after the faction bonus and the 50% reduction.
	EXPECT_EQ(mechanics->adjustEffectValue(target), 143);
}

TEST_F(NewHorizonsHolyWrathTest, SpellImmunityRejectsCastWithoutManaOrDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	target->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::SPELL_IMMUNITY, BonusSource::OTHER, 1, BonusSourceID(),
		BonusSubtypeID(holyWrathSpell())));
	const auto beforeHealth = target->getAvailableHealth();
	const auto beforeMana = attackerSideHero->getManaAvailable();

	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, holyWrathSpell().toSpell());
	EXPECT_FALSE(holyWrathSpell().toSpell()->battleMechanics(&cast)->canBeCastAt(
		spells::Target{spells::Destination(target)}));
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), holyWrathAction(target)));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), beforeMana);
	EXPECT_EQ(target->getAvailableHealth(), beforeHealth);
	EXPECT_EQ(battle()->battleCastSpells(BattleSide::ATTACKER), 0);
}

TEST_F(NewHorizonsHolyWrathTest, FriendlyTargetIsRejectedWithoutManaOrDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepare(120, "core:pikeman", 1000, BattleSide::ATTACKER));
	const auto beforeHealth = target->getAvailableHealth();
	const auto beforeMana = attackerSideHero->getManaAvailable();

	spells::BattleCast cast(battle(), attackerSideHero, spells::Mode::HERO, holyWrathSpell().toSpell());
	EXPECT_FALSE(holyWrathSpell().toSpell()->battleMechanics(&cast)->canBeCastAt(
		spells::Target{spells::Destination(target)}));
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), holyWrathAction(target)));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), beforeMana);
	EXPECT_EQ(target->getAvailableHealth(), beforeHealth);
	EXPECT_EQ(battle()->battleCastSpells(BattleSide::ATTACKER), 0);
}

TEST_F(NewHorizonsHolyWrathTest, V1SavedRosterDoesNotGainTheInstalledSpell)
{
	magicRulesVersion = newHorizonsMagic::RULESET_VERSION;
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto spell = holyWrathSpell();
	ASSERT_FALSE(newHorizonsMagic::spellAllowedBySavedRoster(attackerSideHero->getMagicRules(), spell));
	const auto beforeHealth = target->getAvailableHealth();
	const auto beforeMana = attackerSideHero->getManaAvailable();
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), holyWrathAction(target)));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), beforeMana);
	EXPECT_EQ(target->getAvailableHealth(), beforeHealth);
	EXPECT_EQ(battle()->battleCastSpells(BattleSide::ATTACKER), 0);
}

TEST_F(NewHorizonsHolyWrathTest, V2SavedRosterDoesNotGainTheInstalledSpell)
{
	magicRulesVersion = newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION;
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto spell = holyWrathSpell();
	ASSERT_FALSE(newHorizonsMagic::spellAllowedBySavedRoster(attackerSideHero->getMagicRules(), spell));
	const auto beforeHealth = target->getAvailableHealth();
	const auto beforeMana = attackerSideHero->getManaAvailable();
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), holyWrathAction(target)));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), beforeMana);
	EXPECT_EQ(target->getAvailableHealth(), beforeHealth);
	EXPECT_EQ(battle()->battleCastSpells(BattleSide::ATTACKER), 0);
}
}
