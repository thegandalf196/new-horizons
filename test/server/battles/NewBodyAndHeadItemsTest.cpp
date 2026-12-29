/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/entities/hero/HeroAttributeScale.h"

#include "../../../lib/battle/HeroCommandCoefficient.h"
#include "../../../lib/battle/PhysicalPoison.h"
#include "../../../lib/battle/ShootingRange.h"
#include "../../../lib/mapObjects/ItemDay.h"
#include "../../../server/battles/ItemRoundEffects.h"
#include "../../../server/battles/ItemVictoryRewards.h"

/// The new artifacts for body and head. Effects that share a rule are tested once for the rule.
class NewBodyAndHeadItemsTest : public ReworkedArtifactFixture
{
protected:
	static const CSpell * spell(const char * id) { return SpellID(SpellID::decode(id)).toSpell(); }

	int gainedPower(const char * id) const
	{
		return attackerSideHero->getEffectPower(spell(id)) / heroAttributes::RATING_PER_POINT
			- attackerSideHero->getPrimSkillLevel(PrimarySkill::SPELL_POWER);
	}

	int cost(const char * id) const { return battle()->battleGetSpellCost(spell(id), attackerSideHero); }

	void wasCast(const char * id)
	{
		battle()->getSide(BattleSide::ATTACKER).wisdomCombatState.recordCompletedCast(spell(id)->getId(), std::max<int>(0, battle()->getRound()));
	}

	void takeOff(ArtifactPosition slot) { gameHandler->removeArtifact(ArtifactLocation(attackerSideHero->id, slot)); }

	static int fromItems(const CStack * stack, BonusType type)
	{
		return stack->valOfBonuses(Selector::type()(type).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	}
};

TEST_F(NewBodyAndHeadItemsTest, JerkinHurriesOnlyTheFirstRoundAgainstNeutrals)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:poacherJerkin", ArtifactPosition::TORSO));
	const auto * men = own("core:swordsman");
	beginCombat();
	EXPECT_EQ(fromItems(men, BonusType::STACKS_INITIATIVE_FLAT), 0) << "the enemy hero has an owner";
	const auto neutral = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::BATTLE_MOMENT, BonusSource::OTHER, 1,
		BonusSourceID(), BonusSubtypeID(BonusCustomSubtype::momentAgainstNeutral));
	battle()->addNewBonus(neutral);
	EXPECT_EQ(fromItems(men, BonusType::STACKS_INITIATIVE_FLAT), 2);
	advanceRound();
	EXPECT_EQ(fromItems(men, BonusType::STACKS_INITIATIVE_FLAT), 0);
}

TEST_F(NewBodyAndHeadItemsTest, HarnessDefiesAStrongerEnemy)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:hideHarness")), ArtifactPosition::TORSO);
	defenderSideHero->clearSlots();
	defenderSideHero->addToSlot(SlotID(0), creatureByName("core:archangel"), 500);
	startBattle();
	const auto * men = own("core:swordsman");
	const auto * theirs = enemy("core:swordsman");
	beginCombat();
	EXPECT_EQ(fromItems(men, BonusType::GENERAL_DAMAGE_PREMY), 12);
	EXPECT_EQ(fromItems(theirs, BonusType::GENERAL_DAMAGE_PREMY), 0);
	const auto marked = Selector::typeSubtype(BonusType::BATTLE_MOMENT, BonusSubtypeID(BonusCustomSubtype::momentAgainstStronger));
	EXPECT_TRUE(men->hasBonus(marked));
	EXPECT_FALSE(theirs->hasBonus(marked)) << "only the weaker side is marked";
}

TEST_F(NewBodyAndHeadItemsTest, PricesOfSpells)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:confessorCassock", ArtifactPosition::TORSO));
	const int fire = cost("core:fireball");
	EXPECT_EQ(cost("core:bless"), 0);
	EXPECT_GT(cost("core:curse"), 0);
	wasCast("core:curse");
	EXPECT_EQ(cost("core:bless"), 0) << "a spell of another School does not count";
	wasCast("core:cure");
	EXPECT_GT(cost("core:bless"), 0);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:cinderDiadem")), ArtifactPosition::HEAD);
	EXPECT_EQ(cost("core:fireball"), fire - 1);
}

TEST_F(NewBodyAndHeadItemsTest, SpellPowerOfGroups)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:mitreOfQuietHours", ArtifactPosition::HEAD));
	EXPECT_EQ(gainedPower("core:cure"), 3);
	EXPECT_EQ(gainedPower("core:bless"), 0);
	takeOff(ArtifactPosition::HEAD);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:circletOfTheGlade")), ArtifactPosition::HEAD);
	EXPECT_EQ(gainedPower("new-horizons:summonTrolls"), 3);
	EXPECT_EQ(gainedPower("core:cure"), 0);
	takeOff(ArtifactPosition::HEAD);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:astrologerTurban")), ArtifactPosition::HEAD);
	gameState()->day = 1;
	EXPECT_EQ(gainedPower("core:bless"), 2) << "Light on the first day";
	EXPECT_EQ(gainedPower("core:curse"), 0);
	gameState()->day = 7;
	EXPECT_EQ(gainedPower("core:bless"), 1) << "every School on the seventh day";
	EXPECT_EQ(gainedPower("core:curse"), 1);
}

TEST_F(NewBodyAndHeadItemsTest, PlumedHelmMakesOrdersMoreEfficient)
{
	startGame();
	const auto efficiency = [this] { return heroCommands::attributeEfficiencyPercent(*attackerSideHero, PrimarySkill::ATTACK, 0, true); };
	const int before = efficiency();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:marshalHelm")), ArtifactPosition::HEAD);
	EXPECT_EQ(efficiency(), before + 15);
}

TEST_F(NewBodyAndHeadItemsTest, LaurelRewardsAQuickVictoryOnce)
{
	startGame();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:laurelOfVictory")), ArtifactPosition::HEAD);
	attackerSideHero->setMovementPoints(0);
	EXPECT_EQ(itemVictoryRewards::movementForQuickVictory(*attackerSideHero, 3), 30);
	EXPECT_EQ(itemVictoryRewards::movementForQuickVictory(*attackerSideHero, 4), 0);
	attackerSideHero->setMovementPoints(attackerSideHero->movementPointsLimit() - 10);
	EXPECT_EQ(itemVictoryRewards::movementForQuickVictory(*attackerSideHero, 1), 10);
	attackerSideHero->setMovementPoints(0);
	BattleResult result;
	result.winner = BattleSide::ATTACKER;
	itemVictoryRewards::grant(*gameHandler, *attackerSideHero, result, 2);
	EXPECT_EQ(attackerSideHero->movementPointsRemaining(), 30);
	EXPECT_EQ(itemVictoryRewards::movementForQuickVictory(*attackerSideHero, 1), 0);
}

TEST_F(NewBodyAndHeadItemsTest, DoubletLowersThePriceOfJoining)
{
	startGame();
	EXPECT_EQ(newHorizonsItemDay::joiningPrice(*attackerSideHero, 200), 200);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:envoyDoublet")), ArtifactPosition::TORSO);
	newHorizonsItemDay::beginDay(*attackerSideHero);
	EXPECT_EQ(newHorizonsItemDay::joiningPrice(*attackerSideHero, 200), 150);
}

TEST_F(NewBodyAndHeadItemsTest, BeastsFollowTheWolf)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:wolfHeaddress", ArtifactPosition::HEAD));
	EXPECT_EQ(fromItems(own("core:griffin"), BonusType::STACKS_INITIATIVE_FLAT), 1);
	EXPECT_EQ(fromItems(own("core:royalGriffin", 1), BonusType::STACKS_INITIATIVE_FLAT), 1);
	EXPECT_EQ(fromItems(own("core:swordsman", 2), BonusType::STACKS_INITIATIVE_FLAT), 0);
}

TEST_F(NewBodyAndHeadItemsTest, HoodLengthensTheFirstShots)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:greenwoodHood", ArtifactPosition::HEAD));
	auto * archers = own("core:archer");
	archers->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::LIMITED_SHOOTING_RANGE,
		BonusSource::CREATURE_ABILITY, 8, BonusSourceID()));
	const auto range = [archers] { return battle::shootingRange(*archers, true); };
	const auto usual = range();
	beginCombat();
	EXPECT_EQ(range().maximum, usual.maximum + 1);
	EXPECT_GE(range().fullStrength, usual.fullStrength);
	EXPECT_EQ(archers->getShootingRangeDistance(), usual.maximum + 1);
	advanceRound();
	EXPECT_EQ(range(), usual);
}

TEST_F(NewBodyAndHeadItemsTest, BrigandineRewardsAPatientShot)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:greenwoodBrigandine", ArtifactPosition::TORSO));
	auto * archers = own("core:archer");
	const auto * target = enemy("core:naga");
	const auto at_once = damage(archers, target, true);
	const auto by_hand = damage(archers, target);
	archers->waitedThisTurn = true;
	EXPECT_GT(damage(archers, target, true), at_once);
	EXPECT_EQ(damage(archers, target), by_hand);
}

TEST_F(NewBodyAndHeadItemsTest, GreatHelmHalvesTheFearOfTheEnemy)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:bastionGreatHelm", ArtifactPosition::HEAD));
	auto * men = own("core:swordsman");
	const int calm = men->moraleVal();
	const auto lose = [men](BonusSource source, int points)
	{
		men->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::MORALE, source, -points, BonusSourceID()));
	};
	lose(BonusSource::SPELL_EFFECT, 2);
	EXPECT_EQ(men->moraleVal(), calm - 1);
	lose(BonusSource::OTHER, 1);
	EXPECT_EQ(men->moraleVal(), calm - 2) << "what does not come from the enemy counts in full";
	EXPECT_TRUE(men->hasBonusOfType(BonusType::SPELL_IMMUNITY, BonusSubtypeID(spell("new-horizons:confusion")->getId())));
}

TEST_F(NewBodyAndHeadItemsTest, HauberkHalvesPoison)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:mireScaleHauberk", ArtifactPosition::TORSO));
	auto * men = own("core:swordsman");
	auto * theirs = enemy("core:swordsman");
	ASSERT_TRUE(physicalPoison::apply(men, 101, 0));
	ASSERT_TRUE(physicalPoison::apply(theirs, 101, 0));
	EXPECT_EQ(physicalPoison::tickDamage(theirs), 101);
	EXPECT_EQ(physicalPoison::tickDamage(men), 50);
}

TEST_F(NewBodyAndHeadItemsTest, CrownRaisesOneFallenUndeadStack)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:crownOfKnuckles", ArtifactPosition::HEAD));
	auto * living = own("core:swordsman");
	auto * first = own("core:skeleton", 1);
	auto * second = own("core:walkingDead", 2);
	beginCombat();
	const auto kill = [](CStack * stack)
	{
		int64_t all = stack->getAvailableHealth();
		stack->damage(all);
	};
	kill(living);
	kill(first);
	itemRoundEffects::beginRound(*gameHandler, *battle(), false);
	EXPECT_FALSE(living->alive());
	EXPECT_TRUE(first->alive());
	EXPECT_EQ(first->getCount(), 20);
	kill(second);
	itemRoundEffects::beginRound(*gameHandler, *battle(), false);
	EXPECT_FALSE(second->alive()) << "once in a battle";
}

TEST_F(NewBodyAndHeadItemsTest, LinenGivesTheLargerOfItsTwoAmounts)
{
	startGame();
	attackerSideHero->setPrimarySkill(PrimarySkill::KNOWLEDGE, 1, ChangeValueMode::ABSOLUTE);
	const int before = attackerSideHero->manaRegain();
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("new-horizons:linenVestment")), ArtifactPosition::TORSO);
	EXPECT_EQ(attackerSideHero->manaRegain(), std::max(before + 8, attackerSideHero->manaLimit() * 8 / 100));
}
