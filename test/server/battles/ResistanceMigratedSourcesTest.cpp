/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "BattleTestFixture.h"

#include "../../../lib/CSkillHandler.h"
#include "../../../lib/CStack.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/ConsecratedArmsOrder.h"
#include "../../../lib/battle/NewHorizonsAcademySpecialties.h"
#include "../../../lib/battle/resistance/ResistanceAttack.h"
#include "../../../lib/battle/resistance/ResistanceBonusBridge.h"
#include "../../../lib/battle/resistance/ResistanceSources.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/nativeRules/CapturedRuleSet.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/spells/CSpellHandler.h"
#include "../../../server/CGameHandler.h"

// The protections that were multipliers of their own, measured through the
// battle's own damage calculation under the Resistance rules and, beside each,
// in a battle without them. Expectations are taken from the unprotected damage
// of the same attack.

namespace
{
JsonNode migratedSourcesRules(bool optIn)
{
	JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
	if(optIn)
	{
		rules["resistance"]["rulesetVersion"].Integer() = resistance::RULES_VERSION;
		rules["resistance"]["penetrationCapBasisPoints"].Integer() = 2500;
	}
	return rules;
}

std::shared_ptr<Bonus> migratedSourcesHardened(int permille)
{
	auto marker = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NONE, BonusSource::HERO_SPECIAL,
		permille, BonusSourceID());
	marker->stacking = newHorizonsAcademy::HARDENED_STACKING;
	return marker;
}
}

class ResistanceMigratedSourcesTest : public BattleTestFixture
{
protected:
	CStack * from = nullptr;
	CStack * to = nullptr;

	virtual bool optIn() const { return true; }

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, migratedSourcesRules(optIn()));
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
		startBattle();
		from = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(leftHex), 100);
		to = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
		ASSERT_NE(from, nullptr);
		ASSERT_NE(to, nullptr);
	}

	DamageEstimation estimate(bool retaliation = false) const
	{
		BattleAttackInfo info(from, to, 0, false);
		info.retaliation = retaliation;
		return battle()->calculateDmgRange(info);
	}

	void resist(int32_t basisPoints)
	{
		to->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE, BonusSource::OTHER,
			basisPoints, BonusSourceID(), resistance::subtypeFor(resistance::Kind::MELEE)));
	}

	/// Dauntless Assault on the stack that is struck back at.
	void pray(int faith)
	{
		auto effects = consecratedArms::orderEffects(*battle(), BattleSide::DEFENDER, {to->unitId()},
			{consecratedArms::Prayer::DAUNTLESS_ASSAULT}, consecratedArms::Policy{1}, faith);
		gameHandler->sendAndApply(effects);
	}

	static std::optional<SpellID> shieldOfChaos()
	{
		for(const auto & spell : LIBRARY->spellh->objects)
			if(spell && spell->getJsonKey() == "new-horizons:shieldOfChaos")
				return spell->getId();
		return std::nullopt;
	}
};

class OlderRulesMigratedSourcesTest : public ResistanceMigratedSourcesTest
{
protected:
	bool optIn() const override { return false; }
};

TEST_F(ResistanceMigratedSourcesTest, HardenedIsAResistanceSourceInsideTheCap)
{
	const auto base = estimate();
	EXPECT_EQ(base.resistanceUsedBasisPoints, 0);
	to->addNewBonus(migratedSourcesHardened(150));
	auto hardened = estimate();
	EXPECT_EQ(hardened.resistanceUsedBasisPoints, 1500);
	EXPECT_EQ(hardened.damage.min, resistance::applyToDamage(base.damage.min, 1500));
	EXPECT_EQ(hardened.damage.max, resistance::applyToDamage(base.damage.max, 1500));
	// Beside 40 points of Resistance it completes the cap; it used to multiply: 0.60 x 0.85.
	resist(4000);
	hardened = estimate();
	EXPECT_EQ(hardened.resistanceUsedBasisPoints, 5000);
	EXPECT_EQ(hardened.damage.min, resistance::applyToDamage(base.damage.min, 5000));
}

TEST_F(OlderRulesMigratedSourcesTest, HardenedStillMultipliesInABattleWithoutTheRules)
{
	const auto base = estimate();
	EXPECT_EQ(base.resistanceUsedBasisPoints, -1);
	to->addNewBonus(migratedSourcesHardened(150));
	const auto hardened = estimate();
	EXPECT_EQ(hardened.resistanceUsedBasisPoints, -1);
	EXPECT_NEAR(static_cast<double>(hardened.damage.min), base.damage.min * 0.85, 1.0);
}

TEST_F(ResistanceMigratedSourcesTest, TheWorstCaseOfAnOrdinaryAttackIsHalfOfItsDamage)
{
	const auto base = estimate();
	// Everything a stack can carry at once: Resistance at the cap, Hardened at its
	// ceiling, a statue's protection, a summon's protection and the Armorer of its hero.
	resist(5000);
	to->addNewBonus(migratedSourcesHardened(200));
	to->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::GENERAL_DAMAGE_REDUCTION,
		BonusSource::SPELL_EFFECT, 50, BonusSourceID(SpellID(SpellID::STONE_GAZE))));
	to->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS,
		BonusSource::CREATURE_ABILITY, 7500, BonusSourceID(to->creatureId())));
	defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:armorer")), MasteryLevel::EXPERT,
		ChangeValueMode::ABSOLUTE);
	to->defending = true;
	const auto worst = estimate();
	EXPECT_EQ(worst.resistanceUsedBasisPoints, 5000);
	EXPECT_EQ(worst.damage.min, resistance::applyToDamage(base.damage.min, 5000));
	EXPECT_EQ(worst.damage.max, resistance::applyToDamage(base.damage.max, 5000));
	// The floor itself: half of the unprotected damage, to the point.
	EXPECT_EQ(worst.damage.min, base.damage.min - base.damage.min / 2);
	EXPECT_GE(worst.damage.min * 2, base.damage.min);
}

TEST_F(ResistanceMigratedSourcesTest, TheWorstCaseOfARetaliationIsAQuarterOfItsDamage)
{
	const auto base = estimate(true);
	const auto blow = estimate(false);
	// Dauntless Assault past its older ceiling of 60%: Faith 400 gives 20 + 40.
	pray(400);
	auto weakened = estimate(true);
	EXPECT_EQ(weakened.resistanceUsedBasisPoints, 0);
	EXPECT_EQ(weakened.damage.min, base.damage.min / 2);
	EXPECT_EQ(weakened.damage.max, base.damage.max / 2);
	// A blow that is no retaliation is not weakened.
	EXPECT_EQ(estimate(false).damage.min, blow.damage.min);
	// Resistance at the cap beside it, with Hardened and a statue's protection on top.
	resist(6000);
	to->addNewBonus(migratedSourcesHardened(200));
	to->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::GENERAL_DAMAGE_REDUCTION,
		BonusSource::SPELL_EFFECT, 50, BonusSourceID(SpellID(SpellID::STONE_GAZE))));
	weakened = estimate(true);
	EXPECT_EQ(weakened.resistanceUsedBasisPoints, 5000);
	EXPECT_EQ(weakened.damage.min, resistance::applyToDamage(base.damage.min / 2, 5000));
	EXPECT_EQ(weakened.damage.max, resistance::applyToDamage(base.damage.max / 2, 5000));
	EXPECT_GE(weakened.damage.min * 4 + 3, base.damage.min);
}

TEST_F(ResistanceMigratedSourcesTest, DauntlessAssaultBelowItsCeilingKeepsItsOwnValue)
{
	const auto base = estimate(true);
	pray(150); // 20 + 15 = 35%
	const auto weakened = estimate(true);
	EXPECT_NEAR(static_cast<double>(weakened.damage.min), base.damage.min * 0.65, 1.0);
}

TEST_F(OlderRulesMigratedSourcesTest, DauntlessAssaultKeepsItsOlderCeilingInABattleWithoutTheRules)
{
	const auto base = estimate(true);
	pray(400);
	const auto weakened = estimate(true);
	EXPECT_EQ(weakened.resistanceUsedBasisPoints, -1);
	EXPECT_NEAR(static_cast<double>(weakened.damage.min), base.damage.min * 0.40, 1.0);
}

TEST_F(ResistanceMigratedSourcesTest, ShieldOfChaosIsRecognisedByItsSpellAndParadoxShieldIgnoresPenetration)
{
	const auto chaosSpell = shieldOfChaos();
	if(!chaosSpell)
		GTEST_SKIP() << "the Shield of Chaos spell is not loaded";
	const auto base = estimate();
	const auto largestOnly = [](int32_t value, SpellID spell)
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS,
			BonusSource::SPELL_EFFECT, value, BonusSourceID(spell));
		bonus->valType = BonusValueType::INDEPENDENT_MAX;
		return bonus;
	};
	// A "largest only" 30% of another spell is 30 points; read as Chaos it would be 15.
	const auto other = largestOnly(3000, SpellID(SpellID::SHIELD));
	to->addNewBonus(other);
	EXPECT_EQ(estimate().resistanceUsedBasisPoints, 3000);
	to->removeBonus(other);
	// Spell Power 50: 57.5% today, 42.5 points under the rules.
	const auto chaos = largestOnly(5750, *chaosSpell);
	to->addNewBonus(chaos);
	EXPECT_TRUE(resistance::isShieldOfChaos(*chaos));
	EXPECT_EQ(estimate().resistanceUsedBasisPoints, 4250);
	EXPECT_EQ(estimate().damage.min, resistance::applyToDamage(base.damage.min, 4250));
	to->removeBonus(chaos);
	// A cast that Metamagic halved (25% today) keeps half of the new floor of 35.
	const auto reduced = largestOnly(2500, *chaosSpell);
	to->addNewBonus(reduced);
	EXPECT_EQ(estimate().resistanceUsedBasisPoints, 1750);
	to->removeBonus(reduced);
	// Penetration takes its points from an ordinary cast and none from a Paradox Shield.
	from->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE_PENETRATION, BonusSource::OTHER,
		1000, BonusSourceID(), resistance::subtypeFor(resistance::Kind::MELEE)));
	to->addNewBonus(chaos);
	EXPECT_FALSE(resistance::ignoresPenetration(*to));
	EXPECT_EQ(estimate().resistanceUsedBasisPoints, 3250);
	to->removeBonus(chaos);
	const auto paradox = largestOnly(5750, *chaosSpell);
	paradox->stacking = std::string(resistance::PARADOX_SHIELD_STACKING);
	to->addNewBonus(paradox);
	EXPECT_TRUE(resistance::ignoresPenetration(*to));
	EXPECT_EQ(estimate().resistanceUsedBasisPoints, 4250);
}

TEST_F(ResistanceMigratedSourcesTest, TheRulesAnAIProjectionReadsFromAnOwnedFrameCarryTheBlock)
{
	// An owned battle frame answers getMagicRules() with the document that
	// nativeRules::captureMagicRules returns for the live battle (OwnedBattleFrameSubject.cpp),
	// so a forecast on owned frames resolves Resistance exactly when the battle does.
	const auto * state = battle()->getBattle();
	ASSERT_TRUE(resistance::rulesActive(state->getMagicRules()));
	const auto owned = nativeRules::captureMagicRules(state->getCapturedMagicRules(), state->getMagicRules());
	ASSERT_NE(owned, nullptr);
	EXPECT_TRUE(resistance::rulesActive(owned->document()));
	EXPECT_EQ(resistance::Rules::fromCapturedRules(owned->document()).penetrationCapBasisPoints, 2500);
	EXPECT_EQ(resistance::summonHealthFactor(owned->document()), 2);
	// A copy that does not share the battle's document is compiled from all of it.
	const auto copied = nativeRules::captureMagicRules(nullptr, state->getMagicRules());
	ASSERT_NE(copied, nullptr);
	EXPECT_TRUE(resistance::rulesActive(copied->document()));
}

TEST_F(OlderRulesMigratedSourcesTest, SummonsAndTidesKeepTheirNumbersInABattleWithoutTheRules)
{
	const auto & rules = battle()->getBattle()->getMagicRules();
	EXPECT_EQ(resistance::summonHealthFactor(rules), 1);
	std::vector<Bonus> tide{Bonus(BonusDuration::N_TURNS, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS,
		BonusSource::SECONDARY_SKILL, 3500, BonusSourceID())};
	tide.front().stacking = "new-horizons:elementalTides:earth";
	resistance::appendEarthTideDefense(rules, tide);
	EXPECT_EQ(tide.size(), 1u);
}

TEST_F(ResistanceMigratedSourcesTest, TheEarthTideGivesDefenseBesideItsResistance)
{
	const auto & rules = battle()->getBattle()->getMagicRules();
	const auto earth = [](int32_t value)
	{
		Bonus bonus(BonusDuration::N_TURNS, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, BonusSource::SECONDARY_SKILL,
			value, BonusSourceID());
		bonus.turnsRemain = 1;
		bonus.stacking = "new-horizons:elementalTides:earth";
		return bonus;
	};
	const std::map<int32_t, int32_t> expected{{1500, 2}, {2500, 4}, {3500, 6}, {750, 1}, {1250, 2}, {1750, 3}};
	for(const auto & [older, defense] : expected)
	{
		std::vector<Bonus> tide{earth(older)};
		resistance::appendEarthTideDefense(rules, tide);
		ASSERT_EQ(tide.size(), 2u) << older;
		EXPECT_EQ(tide.back().type, BonusType::PRIMARY_SKILL);
		EXPECT_EQ(tide.back().subtype, BonusSubtypeID(PrimarySkill::DEFENSE));
		EXPECT_EQ(tide.back().val, defense);
		EXPECT_EQ(tide.back().stacking, tide.front().stacking);
		EXPECT_EQ(tide.back().turnsRemain, 1);
	}
	// A tide that is not the Earth tide gains nothing.
	std::vector<Bonus> ebb{earth(1000)};
	ebb.front().stacking = "new-horizons:elementalTides:ebb";
	resistance::appendEarthTideDefense(rules, ebb);
	EXPECT_EQ(ebb.size(), 1u);
	EXPECT_EQ(resistance::summonHealthFactor(rules), 2);
}

TEST_F(ResistanceMigratedSourcesTest, TheCombinationsOfTheSheetThatBonusesAndSkillsCanBuildMeetItsTotals)
{
	// balance_overflow_before_after.csv through the battle's own calculation. The other
	// physical rows need perks or battlefield state and are measured on the table
	// (ResistanceOverflow.ThePhysicalCombinationsComeOutOfTheTableWithTheSameTotals).
	const auto chaosSpell = shieldOfChaos();
	ASSERT_TRUE(chaosSpell.has_value());
	const auto base = estimate();
	const auto older = [](BonusType type, int32_t value, const std::string & stacking = "",
		BonusValueType valueType = BonusValueType::ADDITIVE_VALUE, BonusSource source = BonusSource::OTHER,
		const BonusSourceID & id = BonusSourceID())
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, type, source, value, id);
		bonus->stacking = stacking;
		bonus->valType = valueType;
		return bonus;
	};
	const auto basis = BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS;
	const auto expectMet = [&](const char * row, const std::vector<std::shared_ptr<Bonus>> & bonuses, int32_t effective)
	{
		SCOPED_TRACE(row);
		for(const auto & bonus : bonuses)
			to->addNewBonus(bonus);
		const auto result = estimate();
		EXPECT_EQ(result.resistanceUsedBasisPoints, effective);
		EXPECT_EQ(result.damage.min, resistance::applyToDamage(base.damage.min, effective));
		EXPECT_EQ(result.damage.max, resistance::applyToDamage(base.damage.max, effective));
		for(const auto & bonus : bonuses)
			to->removeBonus(bonus);
	};
	expectMet("Living Armor alone", {older(basis, 7500)}, 5000);
	expectMet("Shield of Chaos (SP 100)", {older(basis, 6500, "", BonusValueType::INDEPENDENT_MAX, BonusSource::SPELL_EFFECT,
		BonusSourceID(*chaosSpell))}, 5000);
	const auto petrified = older(BonusType::GENERAL_DAMAGE_REDUCTION, 50, "", BonusValueType::ADDITIVE_VALUE,
		BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::STONE_GAZE)));
	const auto sorsha = older(BonusType::GENERAL_DAMAGE_REDUCTION, 40,
		"new-horizons:ordinary-creature-specialty:core:sorsha:shieldAndSword", BonusValueType::BASE_NUMBER);
	const auto treantmoot = older(basis, 3000, "new-horizons:ordinary-passive:core:ryland:dendroidProtection");
	// Without a hero's Armorer first: the specialty at the hero's level 1 is its base value.
	defenderSideHero->level = 1;
	expectMet("Sorsha at level 1", {sorsha}, 1000);
	defenderSideHero->level = 7;
	expectMet("Sorsha at level 7", {sorsha}, 1300);
	defenderSideHero->level = 30;
	expectMet("Sorsha at level 30", {sorsha}, 2500);
	// From here the defending hero has Expert Armorer. Its Defense-free rank changes no base damage.
	defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:armorer")), MasteryLevel::EXPERT,
		ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(estimate().resistanceUsedBasisPoints, 1500);
	expectMet("Sorsha Shield and Sword + Armorer", {sorsha}, 4000);
	expectMet("Petrified + Armorer", {petrified}, 5000);
	expectMet("Conflux: Earth tide + Armorer (of four)", {older(basis, 3500, "new-horizons:elementalTides:earth")}, 3500);
	expectMet("Dendroids: Treantmoot + Armorer (of three)", {treantmoot}, 3500);
}

TEST_F(ResistanceMigratedSourcesTest, AnAttackThatNamesTheMagicKindKeepsHardenedAsTheMultiplierItWas)
{
	// A physical attack that names the Magic kind meets no Melee or Ranged Resistance
	// and is protected the older way, so Hardened must neither vanish nor count twice.
	const auto magicBlow = [this]
	{
		BattleAttackInfo info(from, to, 0, false);
		info.damageKind = battle::DamageKind::MAGIC;
		return battle()->calculateDmgRange(info);
	};
	const auto base = magicBlow();
	EXPECT_EQ(base.resistanceUsedBasisPoints, -1);
	// Melee Resistance does not answer it.
	resist(4000);
	EXPECT_EQ(magicBlow().damage.min, base.damage.min);
	to->addNewBonus(migratedSourcesHardened(150));
	const auto hardened = magicBlow();
	EXPECT_EQ(hardened.resistanceUsedBasisPoints, -1);
	EXPECT_NEAR(static_cast<double>(hardened.damage.min), base.damage.min * 0.85, 1.0);
	EXPECT_NEAR(static_cast<double>(hardened.damage.max), base.damage.max * 0.85, 1.0);
	// The same stack struck by an ordinary blow: Hardened inside the cap, once.
	EXPECT_EQ(estimate().resistanceUsedBasisPoints, 5000);
	// Dauntless Assault on a retaliation of the Magic kind: the older step, once.
	BattleAttackInfo answer(from, to, 0, false);
	answer.damageKind = battle::DamageKind::MAGIC;
	answer.retaliation = true;
	const auto before = battle()->calculateDmgRange(answer).damage.min;
	pray(150);
	EXPECT_NEAR(static_cast<double>(battle()->calculateDmgRange(answer).damage.min), before * 0.65, 1.0);
}
