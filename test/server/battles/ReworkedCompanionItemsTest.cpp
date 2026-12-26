/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/battle/resistance/ResistanceMagic.h"
#include "../../../lib/entities/artifact/CArtifact.h"
#include "../../../lib/entities/hero/NewHorizonsDiplomacy.h"
#include "../../../lib/mapObjects/ItemDay.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/MagicHitForCast.h"
#include "../../../lib/spells/SpellBonusProvenance.h"
#include "../../../server/battles/ItemVictoryRewards.h"

/// Items for Dragons, the Undead and diplomats, and items that act on the whole battle.
class ReworkedCompanionItemsTest : public ReworkedArtifactFixture
{
protected:
	void takeOff(ArtifactPosition slot) { gameHandler->removeArtifact(ArtifactLocation(attackerSideHero->id, slot)); }

	void armyOf(const std::vector<const char *> & creatures)
	{
		attackerSideHero->clearSlots();
		for(size_t slot = 0; slot < creatures.size(); ++slot)
			attackerSideHero->addToSlot(SlotID(static_cast<int>(slot)), creatureByName(creatures[slot]), 10);
	}

	int landMovement() const
	{
		return attackerSideHero->valOfBonuses(Selector::typeSubtype(BonusType::MOVEMENT, BonusCustomSubtype::heroMovementLand)
			.And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	}
};

TEST_F(ReworkedCompanionItemsTest, DragonShieldHalvesSmallHeroSpells)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:dragonScaleShield", ArtifactPosition::LEFT_HAND));
	const auto * dragon = own("core:faerieDragon");
	const auto * theirs = enemy("core:faerieDragon");
	const auto * men = own("core:swordsman", 1);
	EXPECT_EQ(spellDamage("core:fireball", defenderSideHero, dragon), 500);
	EXPECT_EQ(spellDamage("core:fireball", defenderSideHero, theirs), 1000);
	EXPECT_EQ(spellDamage("core:fireball", defenderSideHero, men), 1000);
	EXPECT_EQ(spellDamage("core:meteorShower", defenderSideHero, dragon), 1000);
	EXPECT_EQ(men->valOfBonuses(BonusType::RESISTANCE, resistance::subtypeFor(resistance::Kind::MAGIC)), 500);
}

TEST_F(ReworkedCompanionItemsTest, DragonFatherGuardsEveryCreatureOnce)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:powerOfTheDragonFather", ArtifactPosition::TORSO));
	const auto * men = own("core:swordsman");
	const auto * dragon = own("core:faerieDragon", 1);
	EXPECT_EQ(spellDamage("core:magicArrow", defenderSideHero, men), 500);
	EXPECT_EQ(spellDamage("core:magicArrow", defenderSideHero, dragon), 500) << "the Shield inside adds nothing";
	EXPECT_EQ(men->valOfBonuses(BonusType::LEVEL_SPELL_IMMUNITY), 0);
}

TEST_F(ReworkedCompanionItemsTest, CowlHealsUndeadThatDoNotShoot)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:vampiresCowl", ArtifactPosition::SHOULDERS));
	auto * skeletons = own("core:walkingDead");
	const auto * liches = own("core:lich", 1);
	const auto * men = own("core:swordsman", 2);
	auto * target = enemy("core:naga");
	const auto heals = Selector::type()(BonusType::COMBAT_EVENT_TRIGGER).And(Selector::sourceTypeSel(BonusSource::ARTIFACT));
	EXPECT_TRUE(skeletons->hasBonus(heals));
	EXPECT_FALSE(liches->hasBonus(heals));
	EXPECT_FALSE(men->hasBonus(heals));
	EXPECT_EQ(skeletons->valOfBonuses(heals), 1000);
	EXPECT_FALSE(target->hasBonus(heals));
}

TEST_F(ReworkedCompanionItemsTest, BootsMarchFasterWithAnUndeadArmy)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:deadMansBoots")), ArtifactPosition::FEET);
	armyOf({"core:skeleton", "core:lich"});
	EXPECT_EQ(landMovement(), 30);
	armyOf({"core:skeleton", "core:swordsman"});
	EXPECT_EQ(landMovement(), 10);
	armyOf({"core:mummy"});
	EXPECT_EQ(landMovement(), 30) << "Undead of no town count";
}

TEST_F(ReworkedCompanionItemsTest, HourglassRunsDownForBothSides)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:hourglassOfTheEvilHour", ArtifactPosition::MISC1));
	const auto * ours = own("core:swordsman");
	const auto * theirs = enemy("core:swordsman");
	const auto lost = [](const CStack * stack)
	{
		return stack->valOfBonuses(Selector::type()(BonusType::LUCK).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	};
	beginCombat();
	const int first = battle()->getRound();
	for(int round = first; round < first + 7; ++round)
	{
		EXPECT_EQ(lost(ours), -std::min(5, round)) << round;
		EXPECT_EQ(lost(theirs), -std::min(5, round)) << round;
		advanceRound();
	}
}

TEST_F(ReworkedCompanionItemsTest, OrbOfVulnerabilityHalvesProtection)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:orbOfVulnerability", ArtifactPosition::MISC1));
	auto * guarded = enemy("core:swordsman");
	guarded->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE, BonusSource::OTHER, 4000,
		BonusSourceID(), resistance::subtypeFor(resistance::Kind::MAGIC), BonusValueType::ADDITIVE_VALUE));
	const auto * immune = enemy("core:blackDragon", 1);
	const auto * bolt = SpellID(SpellID::LIGHTNING_BOLT).toSpell();
	const auto used = [&](const battle::Unit & target)
	{
		return resistance::magicHitFor(*battle(), *bolt, attackerSideHero, spells::Mode::HERO, target)->usedBasisPoints;
	};
	EXPECT_EQ(used(*guarded), 2000);
	EXPECT_EQ(used(*immune), 5000);
	EXPECT_EQ(resistance::shownMagicResistance(*battle(), *guarded).value_or(-1), 2000);
	takeOff(ArtifactPosition::MISC1);
	EXPECT_EQ(used(*guarded), 4000);
}

TEST_F(ReworkedCompanionItemsTest, DiplomatsRingServesAHeroWithoutDiplomacy)
{
	newHorizonsDiplomacy::ForecastInput input;
	input.usesNewHorizonsRules = true;
	input.encounterEligible = true;
	input.heroArmyValue = 1000;
	input.creatureArmyValue = 90;
	input.joiningAmount = 5;
	EXPECT_FALSE(resolveForecast(input).willing);
	input.itemPoints = 10;
	EXPECT_TRUE(resolveForecast(input).willing);
	EXPECT_EQ(resolveForecast(input).thresholdPercent, 10);
	input.skillRank = 1;
	EXPECT_EQ(resolveForecast(input).thresholdPercent, 35);
}

TEST_F(ReworkedCompanionItemsTest, DiplomatsSuitPassesNeutralArmiesFromTheNextDay)
{
	startGame();
	EXPECT_FALSE(attackerSideHero->mayPassNeutralArmies());
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:unusedArtifact1")), ArtifactPosition::SHOULDERS);
	EXPECT_EQ(attackerSideHero->mayPassNeutralArmies(), attackerSideHero->wasWornAtDawn(ArtifactID(ArtifactID::decode("core:unusedArtifact1"))));
	newHorizonsItemDay::beginDay(*attackerSideHero);
	EXPECT_TRUE(attackerSideHero->mayPassNeutralArmies());
	attackerSideHero->setNewHorizonsDiplomacyState(3, ObjectInstanceID(7), -1, -1);
	EXPECT_TRUE(attackerSideHero->isNewHorizonsCreaturePacified(ObjectInstanceID(7), 3));
	EXPECT_FALSE(attackerSideHero->isNewHorizonsCreaturePacified(ObjectInstanceID(7), 4));
}

TEST_F(ReworkedCompanionItemsTest, NeutralityServesNeutralCreatures)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:unusedArtifact2", ArtifactPosition::TORSO));
	const auto * nomads = own("core:nomad");
	const auto * men = own("core:swordsman", 1);
	const auto from = [](const CStack * stack, BonusType type)
	{
		return stack->valOfBonuses(Selector::type()(type).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	};
	EXPECT_EQ(from(nomads, BonusType::MORALE), 1);
	EXPECT_EQ(from(nomads, BonusType::LUCK), 1);
	EXPECT_EQ(from(nomads, BonusType::RESISTANCE), 1500) << "5 points of each kind";
	EXPECT_EQ(from(men, BonusType::MORALE) + from(men, BonusType::LUCK) + from(men, BonusType::RESISTANCE), 0);
}

TEST_F(ReworkedCompanionItemsTest, UndertakerIsPaidForTheFallen)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:amuletOfTheUndertaker")), ArtifactPosition::NECK);
	BattleResult result;
	result.winner = BattleSide::ATTACKER;
	const auto pikeman = creatureByName("core:pikeman");
	const int price = pikeman.toCreature()->getRecruitCost(EGameResID::GOLD);
	result.casualties[BattleSide::DEFENDER][pikeman] = 20;
	result.casualties[BattleSide::ATTACKER][pikeman] = 500;
	EXPECT_EQ(itemVictoryRewards::goldForFallen(*attackerSideHero, result), 20 * price * 5 / 100);
	result.casualties[BattleSide::DEFENDER][creatureByName("core:archangel")] = 50;
	EXPECT_EQ(itemVictoryRewards::goldForFallen(*attackerSideHero, result), 1000);
	takeOff(ArtifactPosition::NECK);
	EXPECT_EQ(itemVictoryRewards::goldForFallen(*attackerSideHero, result), 0);
}

TEST_F(ReworkedCompanionItemsTest, RingOfTheMagiWeakensOnlyTheShortening)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:ringOfTheMagi", ArtifactPosition::RIGHT_RING));
	const auto share = [this](const CGHeroInstance * hero)
	{
		spells::BattleCast parameters(battle(), hero, spells::Mode::HERO, SpellID(SpellID::BLIND).toSpell());
		const auto mechanics = SpellID(SpellID::BLIND).toSpell()->battleMechanics(&parameters);
		return spells::effectCastFor(*mechanics, *battle(), hero->getCasterOwner(), SpellID::BLIND, SpellID::BLIND).durationSharePercent;
	};
	EXPECT_EQ(share(attackerSideHero), 50);
	EXPECT_EQ(share(defenderSideHero), 100);
}
