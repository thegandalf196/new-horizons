/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"

#include "BattleTestFixture.h"

#include "../../../AI/BattleAI/HypotheticBattle.h"
#include "../../../lib/CStack.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/CBattleInfoCallback.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsAcademySpecialties.h"
#include "../../../lib/battle/resistance/DamageClassification.h"
#include "../../../lib/battle/resistance/ResistanceAttackPreparation.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceMath.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/spells/IncomingMagicalDamage.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

#include <vcmi/Environment.h>

// Magic Shot: the shot of a creature that bears MAGIC_SHOT. Nothing in the
// shipped content grants the bonus yet, so the fixture grants it to an
// ordinary shooter. Under the Resistance rules the shot is magical, struck
// against the reference Defense of the rules block, and meets Magic
// Resistance; in melee the same creature is an ordinary physical attacker.

namespace
{
class MagicShotEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit MagicShotEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};
}

class ResistanceMagicShotTest : public BattleTestFixture
{
protected:
	CStack * shooter = nullptr;
	CStack * target = nullptr;

	virtual bool optIn() const { return true; }

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		if(optIn())
			resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	void SetUp() override
	{
		BattleTestFixture::SetUp();
		startGame();
		startBattle();
		shooter = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(leftHex - 5), 300);
		target = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(rightHex), 200);
		ASSERT_NE(shooter, nullptr);
		ASSERT_NE(target, nullptr);
	}

	static void grant(CStack * stack, BonusType type, int32_t value, const BonusSubtypeID & subtype = BonusSubtypeID())
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, value, BonusSourceID(), subtype));
	}

	void makeMagicShooter()
	{
		grant(shooter, BonusType::MAGIC_SHOT, 1);
	}

	DamageRange shot() const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(shooter, target, 0, true)).damage;
	}
};

/// A creature whose attack is magical by its nature, with no Magic Shot.
class ResistanceMagicalAttackTest : public ResistanceMagicShotTest
{
protected:
	CStack * lich = nullptr;

	void SetUp() override
	{
		ResistanceMagicShotTest::SetUp();
		lich = addStack(BattleSide::ATTACKER, creatureByName("core:lich"), BattleHex(leftHex - 5 + 2 * GameConstants::BFIELD_WIDTH), 40);
		ASSERT_NE(lich, nullptr);
		ASSERT_FALSE(BattleAttackInfo(lich, target, 0, true).physicalDamage);
	}

	DamageRange cloud() const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(lich, target, 0, true)).damage;
	}

	void expectCloud(const DamageRange & open, int32_t usedBasisPoints) const
	{
		EXPECT_EQ(cloud().min, resistance::applyToDamage(open.min, usedBasisPoints));
		EXPECT_EQ(cloud().max, resistance::applyToDamage(open.max, usedBasisPoints));
	}

	void petrify()
	{
		target->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::GENERAL_DAMAGE_REDUCTION, BonusSource::SPELL_EFFECT,
			50, BonusSourceID(SpellID(SpellID::STONE_GAZE)), BonusSubtypeID(BonusCustomSubtype::damageTypeAll)));
	}

	void harden()
	{
		auto marker = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NONE, BonusSource::OTHER, 300, BonusSourceID());
		marker->stacking = newHorizonsAcademy::HARDENED_STACKING;
		target->addNewBonus(marker);
		ASSERT_EQ(newHorizonsAcademy::hardenedPermille(*target), 300);
	}
};

class MagicalAttackWithoutResistanceRulesTest : public ResistanceMagicalAttackTest
{
protected:
	bool optIn() const override { return false; }
};

class MagicShotWithoutResistanceRulesTest : public ResistanceMagicShotTest
{
protected:
	bool optIn() const override { return false; }
};

TEST_F(ResistanceMagicShotTest, OnlyTheShotOfABearerIsMagical)
{
	const BattleAttackInfo ordinary(shooter, target, 0, true);
	EXPECT_TRUE(ordinary.physicalDamage);
	EXPECT_FALSE(ordinary.magicShot);
	makeMagicShooter();
	const BattleAttackInfo magical(shooter, target, 0, true);
	EXPECT_FALSE(magical.physicalDamage);
	EXPECT_TRUE(magical.magicShot);
	EXPECT_EQ(battle::damageKind(magical), battle::DamageKind::MAGIC);
	const BattleAttackInfo blow(shooter, target, 0, false);
	EXPECT_TRUE(blow.physicalDamage);
	EXPECT_FALSE(blow.magicShot);
	EXPECT_EQ(battle::damageKind(blow), battle::DamageKind::MELEE);
}

TEST_F(ResistanceMagicShotTest, TheTargetsDefenseIsNotReadAndMagicResistanceIs)
{
	makeMagicShooter();
	const auto open = shot();
	ASSERT_GT(open.min, 50);
	grant(target, BonusType::PRIMARY_SKILL, 20, BonusSubtypeID(PrimarySkill::DEFENSE));
	EXPECT_EQ(shot().min, open.min);
	EXPECT_EQ(shot().max, open.max);
	grant(target, BonusType::RESISTANCE, 4000, resistance::subtypeFor(resistance::Kind::RANGED));
	grant(target, BonusType::RESISTANCE, 4000, resistance::subtypeFor(resistance::Kind::MELEE));
	EXPECT_EQ(shot().min, open.min);
	// Not a spell: nothing grounds it.
	grant(target, BonusType::SPELL_GROUNDING, 5);
	EXPECT_EQ(shot().min, open.min);
	grant(target, BonusType::RESISTANCE, 2500, resistance::subtypeFor(resistance::Kind::MAGIC));
	EXPECT_EQ(shot().min, resistance::applyToDamage(open.min, 2500));
	EXPECT_EQ(shot().max, resistance::applyToDamage(open.max, 2500));
	const auto breakdown = resistance::forMagicalAttack(*battle(), BattleAttackInfo(shooter, target, 0, true));
	ASSERT_TRUE(breakdown);
	EXPECT_EQ(breakdown->usedBasisPoints, 2500);
	EXPECT_FALSE(resistance::forMagicalAttack(*battle(), BattleAttackInfo(shooter, target, 0, false)));
}

TEST_F(ResistanceMagicShotTest, TheShootersAttackStillCounts)
{
	makeMagicShooter();
	const auto open = shot();
	grant(shooter, BonusType::PRIMARY_SKILL, 6, BonusSubtypeID(PrimarySkill::ATTACK));
	EXPECT_GT(shot().min, open.min);
}

TEST_F(ResistanceMagicShotTest, AnOrdinaryShotOfTheSameCreatureStillContestsDefense)
{
	const auto open = shot();
	grant(target, BonusType::PRIMARY_SKILL, 20, BonusSubtypeID(PrimarySkill::DEFENSE));
	EXPECT_LT(shot().min, open.min);
}

TEST_F(ResistanceMagicShotTest, ItsBlowInMeleeContestsDefenseAndMeetsMeleeResistance)
{
	makeMagicShooter();
	const auto blow = [this] { return battle()->calculateDmgRange(BattleAttackInfo(shooter, target, 0, false)).damage.min; };
	const auto open = blow();
	ASSERT_GT(open, 10);
	grant(target, BonusType::RESISTANCE, 5000, resistance::subtypeFor(resistance::Kind::MAGIC));
	EXPECT_EQ(blow(), open);
	grant(target, BonusType::RESISTANCE, 3000, resistance::subtypeFor(resistance::Kind::MELEE));
	EXPECT_EQ(blow(), resistance::applyToDamage(open, 3000));
	const auto resisted = blow();
	grant(target, BonusType::PRIMARY_SKILL, 20, BonusSubtypeID(PrimarySkill::DEFENSE));
	EXPECT_LT(blow(), resisted);
}

TEST_F(ResistanceMagicShotTest, AStackImmuneToAllMagicTakesHalf)
{
	makeMagicShooter();
	const auto open = shot();
	grant(target, BonusType::LEVEL_SPELL_IMMUNITY, 4);
	EXPECT_EQ(shot().min, open.min);
	grant(target, BonusType::LEVEL_SPELL_IMMUNITY, 5);
	EXPECT_NEAR(static_cast<double>(shot().min), open.min / 2.0, 1.0);
}

TEST_F(ResistanceMagicShotTest, TheForecastTheCopyOfTheAIAndTheDealtShotAgree)
{
	makeMagicShooter();
	const auto open = shot();
	grant(target, BonusType::PRIMARY_SKILL, 20, BonusSubtypeID(PrimarySkill::DEFENSE));
	grant(target, BonusType::RESISTANCE, 5000, resistance::subtypeFor(resistance::Kind::MAGIC));
	const auto forecast = shot();
	EXPECT_EQ(forecast.min, resistance::applyToDamage(open.min, 5000));

	MagicShotEnvironment environment(gameState());
	auto callback = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	auto projection = std::make_shared<HypotheticBattle>(&environment, callback);
	const BattleAttackInfo projected(projection->getForUpdate(shooter->unitId()).get(),
		projection->getForUpdate(target->unitId()).get(), 0, true);
	ASSERT_TRUE(projected.magicShot);
	const auto estimateOfTheAI = projection->calculateDmgRange(projected).damage;
	EXPECT_EQ(estimateOfTheAI.min, forecast.min);
	EXPECT_EQ(estimateOfTheAI.max, forecast.max);

	beginCombat();
	const auto health = target->getAvailableHealth();
	battle()->activeStack = shooter->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(shooter->unitSide()),
		BattleAction::makeShotAttack(shooter, target)));
	const auto dealt = health - target->getAvailableHealth();
	EXPECT_GE(dealt, forecast.min);
	EXPECT_LE(dealt, forecast.max);
	EXPECT_LT(dealt, open.min);
}

TEST_F(MagicShotWithoutResistanceRulesTest, ABearerShootsAsAnyMagicalShooterDoesAndStillContestsDefense)
{
	makeMagicShooter();
	const BattleAttackInfo magical(shooter, target, 0, true);
	EXPECT_FALSE(magical.physicalDamage);
	EXPECT_FALSE(resistance::forMagicalAttack(*battle(), magical));
	const auto open = shot();
	grant(target, BonusType::RESISTANCE, 5000, resistance::subtypeFor(resistance::Kind::MAGIC));
	grant(target, BonusType::LEVEL_SPELL_IMMUNITY, 5);
	EXPECT_EQ(shot().min, open.min);
	grant(target, BonusType::PRIMARY_SKILL, 20, BonusSubtypeID(PrimarySkill::DEFENSE));
	EXPECT_LT(shot().min, open.min);
}

TEST_F(ResistanceMagicalAttackTest, AShotAtAStatueWithMagicFiftyLosesFiftyNotSeventyFive)
{
	const auto open = cloud();
	ASSERT_GT(open.min, 50);
	petrify();
	expectCloud(open, 0);
	grant(target, BonusType::RESISTANCE, 5000, resistance::subtypeFor(resistance::Kind::MAGIC));
	expectCloud(open, 5000);
}

TEST_F(ResistanceMagicalAttackTest, HardenedDoesNotLowerIt)
{
	const auto open = cloud();
	ASSERT_NO_FATAL_FAILURE(harden());
	expectCloud(open, 0);
	grant(target, BonusType::RESISTANCE, 5000, resistance::subtypeFor(resistance::Kind::MAGIC));
	expectCloud(open, 5000);
	// The same marker is Ranged Resistance against an ordinary shot.
	const auto arrow = shot();
	target->removeBonusesRecursive(Selector::type()(BonusType::NONE));
	EXPECT_GT(shot().min, arrow.min);
}

TEST_F(ResistanceMagicalAttackTest, TheStatueAndHardenedProtectAMagicShotNoMoreThanACloud)
{
	makeMagicShooter();
	const auto open = shot();
	petrify();
	ASSERT_NO_FATAL_FAILURE(harden());
	EXPECT_EQ(shot().min, open.min);
	EXPECT_EQ(shot().max, open.max);
}

TEST_F(ResistanceMagicalAttackTest, VulnerabilityComesBeforeTheResistance)
{
	const auto open = cloud();
	grant(target, BonusType::MORE_DAMAGE_FROM_SPELL, 50);
	const auto raised = cloud();
	EXPECT_EQ(raised.min, spells::scaleIncomingMagicalDamage(open.min, 50));
	EXPECT_EQ(raised.max, spells::scaleIncomingMagicalDamage(open.max, 50));
	grant(target, BonusType::RESISTANCE, 5000, resistance::subtypeFor(resistance::Kind::MAGIC));
	expectCloud(raised, 5000);
}

TEST_F(ResistanceMagicalAttackTest, AStackImmuneToMagicalDamageTakesNone)
{
	ASSERT_GT(cloud().min, 0);
	grant(target, BonusType::MAGICAL_DAMAGE_IMMUNITY, 1);
	EXPECT_EQ(cloud().min, 0);
	EXPECT_EQ(cloud().max, 0);
	makeMagicShooter();
	EXPECT_EQ(shot().max, 0);
}

TEST_F(ResistanceMagicalAttackTest, ThePointsOfTheAttackerAndOfTheAttackShareTheCap)
{
	const auto open = cloud();
	grant(target, BonusType::RESISTANCE, 5000, resistance::subtypeFor(resistance::Kind::MAGIC));
	grant(lich, BonusType::RESISTANCE_PENETRATION, 1000, resistance::subtypeFor(resistance::Kind::MAGIC));
	expectCloud(open, 4000);
	// Ten more points of the attack itself, as Arcane Supremacy gives them.
	EXPECT_EQ(resistance::magicResistanceForAttack(*battle(), lich, *target, 1000), std::optional<int32_t>(3000));
	// Together never more than the cap of 25.
	grant(lich, BonusType::RESISTANCE_PENETRATION, 1000, resistance::subtypeFor(resistance::Kind::MAGIC));
	EXPECT_EQ(resistance::magicResistanceForAttack(*battle(), lich, *target, 1000), std::optional<int32_t>(2500));
	grant(lich, BonusType::RESISTANCE_PENETRATION, 2000, resistance::subtypeFor(resistance::Kind::MAGIC));
	expectCloud(open, 2500);
}

TEST_F(MagicalAttackWithoutResistanceRulesTest, TheOlderProtectionsAndTheOlderOrderStay)
{
	const auto open = cloud();
	petrify();
	const auto statue = cloud();
	EXPECT_LT(statue.min, open.min);
	ASSERT_NO_FATAL_FAILURE(harden());
	EXPECT_LT(cloud().min, statue.min);
	const auto hardened = cloud();
	grant(target, BonusType::MORE_DAMAGE_FROM_SPELL, 50);
	EXPECT_EQ(cloud().min, spells::scaleIncomingMagicalDamage(hardened.min, 50));
	EXPECT_EQ(cloud().max, spells::scaleIncomingMagicalDamage(hardened.max, 50));
}
