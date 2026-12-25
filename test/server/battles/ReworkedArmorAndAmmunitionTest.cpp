/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/battle/SideInBattle.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceValue.h"
#include "../../../lib/spells/BattleSpellMechanics.h"

/// Head, torso, feet, neck and shoulder items, and what archers carry.
class ReworkedArmorAndAmmunitionTest : public ReworkedArtifactFixture
{
protected:
	int gained(PrimarySkill attribute) const
	{
		return attackerSideHero->getPrimSkillLevel(attribute) - 100;
	}
	static int resistancePoints(const CStack * stack, resistance::Kind kind)
	{
		return resistance::effectiveBasisPointsOf(*stack, kind) / 100;
	}
	static bool petrifiable(const CStack * stack)
	{
		return !stack->hasBonusOfType(BonusType::SPELL_IMMUNITY, BonusSubtypeID(SpellID(SpellID::STONE_GAZE)));
	}
};

TEST_F(ReworkedArmorAndAmmunitionTest, CrownOfTheSupremeMagiLendsManaForTheBattle)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:crownOfTheSupremeMagi", ArtifactPosition::HEAD));
	EXPECT_EQ(gained(PrimarySkill::KNOWLEDGE), 0);
	EXPECT_EQ(battle()->getSide(BattleSide::ATTACKER).additionalMana, battle()->getSide(BattleSide::DEFENDER).additionalMana + 20);
}

TEST_F(ReworkedArmorAndAmmunitionTest, ThunderHelmetServesAirAndKnowledge)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:thunderHelmet", ArtifactPosition::HEAD));
	const auto * target = enemy("core:marksman");
	EXPECT_EQ(gained(PrimarySkill::KNOWLEDGE), 10);
	EXPECT_EQ(gained(PrimarySkill::SPELL_POWER), 0);
	EXPECT_EQ(spellDamage("core:lightningBolt", attackerSideHero, target), 1150);
	EXPECT_EQ(spellDamage("core:fireball", attackerSideHero, target), 1000);
}

TEST_F(ReworkedArmorAndAmmunitionTest, PetrifiedWoodCoversShooters)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:breastplateOfPetrifiedWood", ArtifactPosition::TORSO));
	const auto * shooter = own("core:marksman");
	const auto * fighter = own("core:swordsman", 1);
	EXPECT_EQ(resistancePoints(shooter, resistance::Kind::RANGED), 10);
	EXPECT_EQ(resistancePoints(shooter, resistance::Kind::MELEE), 0);
	EXPECT_EQ(resistancePoints(fighter, resistance::Kind::RANGED), 0);
}

TEST_F(ReworkedArmorAndAmmunitionTest, RibCageStrengthensUndead)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:ribCage", ArtifactPosition::TORSO));
	EXPECT_EQ(own("core:vampire", 1)->getMaxHealth() * 10, enemy("core:vampire", 1)->getMaxHealth() * 11);
	EXPECT_EQ(own("core:marksman")->getMaxHealth(), enemy("core:marksman")->getMaxHealth());
}

TEST_F(ReworkedArmorAndAmmunitionTest, BasiliskScalesProtectStrongCreatures)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:scalesOfTheGreaterBasilisk", ArtifactPosition::TORSO));
	const auto * weak = own("core:griffin");
	const auto * strong = own("core:swordsman", 1);
	EXPECT_EQ(resistancePoints(weak, resistance::Kind::MELEE), 0);
	EXPECT_EQ(resistancePoints(strong, resistance::Kind::MELEE), 10);
	EXPECT_TRUE(petrifiable(weak));
	EXPECT_FALSE(petrifiable(strong));
	const auto * basilisk = enemy("core:basilisk", 1);
	const auto * gaze = SpellID(SpellID::STONE_GAZE).toSpell();
	spells::BattleCast cast(battle(), basilisk, spells::Mode::PASSIVE, gaze);
	EXPECT_FALSE(gaze->battleMechanics(&cast)->isReceptive(strong));
	EXPECT_TRUE(gaze->battleMechanics(&cast)->isReceptive(weak));
}

TEST_F(ReworkedArmorAndAmmunitionTest, CyclopsTunicRaisesSiege)
{
	startGame();
	const auto siege = [this]
	{
		const auto capabilities = attackerSideHero->getSiegeCapabilities();
		return capabilities ? capabilities->siegeRating : -1;
	};
	const int before = siege();
	ASSERT_GE(before, 0);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:tunicOfTheCyclopsKing")), ArtifactPosition::TORSO);
	EXPECT_EQ(siege(), before + 20);
}

TEST_F(ReworkedArmorAndAmmunitionTest, BrimstoneDampensFireOfBothHeroes)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:breastplateOfBrimstone", ArtifactPosition::TORSO));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	EXPECT_EQ(spellDamage("core:fireball", defenderSideHero, ours), 600);
	EXPECT_EQ(spellDamage("core:fireball", attackerSideHero, ours), 600);
	EXPECT_EQ(spellDamage("core:iceBolt", defenderSideHero, ours), 1000);
	EXPECT_EQ(spellDamage("core:fireball", attackerSideHero, theirs), 1000);
}

TEST_F(ReworkedArmorAndAmmunitionTest, TitansCuirassTradesKnowledgeForDefense)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:titansCuirass", ArtifactPosition::TORSO));
	EXPECT_EQ(gained(PrimarySkill::DEFENSE), 15);
	EXPECT_EQ(gained(PrimarySkill::KNOWLEDGE), -10);
	EXPECT_EQ(gained(PrimarySkill::SPELL_POWER), 0);
	EXPECT_EQ(own("core:archangel", 1)->getMaxHealth() * 10, enemy("core:archangel", 1)->getMaxHealth() * 11);
	EXPECT_EQ(own("core:cavalier")->getMaxHealth(), enemy("core:cavalier")->getMaxHealth());
}

TEST_F(ReworkedArmorAndAmmunitionTest, SandalsReconcileGoodAndNeutral)
{
	startGame();
	const auto movement = attackerSideHero->movementPointsLimit();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:sandalsOfTheSaint")), ArtifactPosition::FEET);
	EXPECT_EQ(attackerSideHero->movementPointsLimit(), movement + 20);
	EXPECT_TRUE(attackerSideHero->hasBonusOfType(BonusType::ALIGNMENT_MIX, BonusCustomSubtype::alignment(EAlignment::GOOD)));
	EXPECT_TRUE(attackerSideHero->hasBonusOfType(BonusType::ALIGNMENT_MIX, BonusCustomSubtype::alignment(EAlignment::NEUTRAL)));
	EXPECT_FALSE(attackerSideHero->hasBonusOfType(BonusType::ALIGNMENT_MIX, BonusCustomSubtype::alignment(EAlignment::EVIL)));
	EXPECT_EQ(attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK), defenderSideHero->getPrimSkillLevel(PrimarySkill::ATTACK));
}

TEST_F(ReworkedArmorAndAmmunitionTest, LionsShieldGivesCourage)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:lionsShieldOfCourage", ArtifactPosition::LEFT_HAND));
	const auto * ours = own("core:marksman");
	EXPECT_EQ(ours->valOfBonuses(Selector::type()(BonusType::MORALE).And(Selector::sourceTypeSel(BonusSource::ARTIFACT))), 2);
	EXPECT_EQ(resistancePoints(ours, resistance::Kind::MELEE), 10);
	EXPECT_EQ(gainedAttack(), 0);
}

TEST_F(ReworkedArmorAndAmmunitionTest, FlameTongueStrengthensDragons)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:redDragonFlameTongue", ArtifactPosition::RIGHT_HAND));
	const auto * dragon = own("core:redDragon", 1);
	const auto * fighter = own("core:swordsman");
	const auto * theirDragon = enemy("core:redDragon", 1);
	const auto * theirFighter = enemy("core:swordsman");
	EXPECT_NEAR(percentMore(damage(dragon, theirDragon), damage(theirDragon, dragon)), 15, 0.5);
	EXPECT_EQ(damage(fighter, theirFighter), damage(theirFighter, fighter));
}

TEST_F(ReworkedArmorAndAmmunitionTest, DragonScaleArmorDampensFourElements)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:dragonScaleArmor", ArtifactPosition::TORSO));
	const auto * ours = own("core:marksman");
	for(const auto * spell : {"core:fireball", "core:iceBolt", "core:lightningBolt", "core:meteorShower"})
		EXPECT_EQ(spellDamage(spell, defenderSideHero, ours), 750) << spell;
	EXPECT_EQ(spellDamage("core:magicArrow", defenderSideHero, ours), 1000);
}

TEST_F(ReworkedArmorAndAmmunitionTest, DragonboneGreavesHastenDragons)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:dragonboneGreaves", ArtifactPosition::FEET));
	EXPECT_EQ(own("core:redDragon", 1)->getMovementRange(), enemy("core:redDragon", 1)->getMovementRange() + 2);
	EXPECT_EQ(own("core:griffin")->getMovementRange(), enemy("core:griffin")->getMovementRange());
}

TEST_F(ReworkedArmorAndAmmunitionTest, DragonWingTabardHastensFlyers)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:dragonWingTabard", ArtifactPosition::SHOULDERS));
	const auto * flyer = own("core:griffin");
	const auto * theirFlyer = enemy("core:griffin");
	EXPECT_EQ(flyer->getMovementRange(), theirFlyer->getMovementRange() + 1);
	EXPECT_EQ(flyer->getInitiative(), theirFlyer->getInitiative() + 1);
	EXPECT_EQ(own("core:swordsman", 1)->getInitiative(), enemy("core:swordsman", 1)->getInitiative());
}

TEST_F(ReworkedArmorAndAmmunitionTest, NecklaceOfDragonteethPiercesMagicResistance)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:necklaceOfDragonteeth", ArtifactPosition::NECK));
	const resistance::Rules rules = resistance::Rules::fromCapturedRules(battle()->getMagicRules());
	EXPECT_EQ(resistance::penetrationBasisPointsOf(attackerSideHero, resistance::Kind::MAGIC, rules, 0), 1000);
	EXPECT_EQ(resistance::penetrationBasisPointsOf(own("core:marksman"), resistance::Kind::MAGIC, rules, 0), 1000);
	EXPECT_EQ(resistance::penetrationBasisPointsOf(defenderSideHero, resistance::Kind::MAGIC, rules, 0), 0);
}

TEST_F(ReworkedArmorAndAmmunitionTest, CrownOfDragontoothMultipliesOwnMagic)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:crownOfDragontooth", ArtifactPosition::HEAD));
	EXPECT_EQ(gained(PrimarySkill::SPELL_POWER), 15);
	EXPECT_EQ(gained(PrimarySkill::KNOWLEDGE), 15);
	EXPECT_EQ(gainedAttack(), 0);
}

TEST_F(ReworkedArmorAndAmmunitionTest, SpyglassSeesFarther)
{
	startGame();
	const auto before = attackerSideHero->valOfBonuses(BonusType::SIGHT_RADIUS);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:spyglass")), ArtifactPosition::MISC1);
	EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::SIGHT_RADIUS), before + 3);
}

TEST_F(ReworkedArmorAndAmmunitionTest, CherrywoodBowArmsLowShooters)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:bowOfElvenCherrywood", ArtifactPosition::MISC1));
	const auto * low = own("core:marksman");
	const auto * high = own("core:powerLich", 1);
	const auto * armored = enemy("core:archangel");
	const auto * ourArmored = own("core:archangel", 2);
	const auto * theirLow = enemy("core:marksman", 1);
	const auto * theirHigh = enemy("core:powerLich", 2);
	EXPECT_NEAR(percentMore(damage(low, armored, true), damage(theirLow, ourArmored, true)), 10, 0.7);
	EXPECT_EQ(damage(low, armored), damage(theirLow, ourArmored));
	EXPECT_EQ(damage(high, armored, true), damage(theirHigh, ourArmored, true));
}

TEST_F(ReworkedArmorAndAmmunitionTest, UnicornBowstringHastensShooters)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:bowstringOfTheUnicornsMane", ArtifactPosition::MISC1));
	EXPECT_EQ(own("core:marksman")->getInitiative(), enemy("core:marksman")->getInitiative() + 2);
	EXPECT_EQ(own("core:swordsman", 1)->getInitiative(), enemy("core:swordsman", 1)->getInitiative());
}

TEST_F(ReworkedArmorAndAmmunitionTest, AngelFeatherArrowsPierceArmor)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:angelFeatherArrows", ArtifactPosition::MISC1));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	const auto * ourArmored = own("core:archangel", 1);
	const auto * armored = enemy("core:archangel", 1);
	EXPECT_GT(damage(ours, armored, true), damage(theirs, ourArmored, true));
	EXPECT_EQ(damage(ours, armored), damage(theirs, ourArmored));
}
