/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/NewHorizonsBloodrage.h"
#include "../../../lib/battle/NewHorizonsDemonicGating.h"
#include "../../../lib/battle/NewHorizonsElementalTides.h"
#include "../../../lib/battle/NewHorizonsIronWill.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/entities/artifact/ArtifactUtils.h"
#include "../../../lib/entities/hero/HomelandRegalia.h"
#include "../../../lib/entities/hero/NecromancyItems.h"
#include "../../../lib/entities/hero/NewHorizonsNecromancy.h"
#include "../../../server/battles/ItemOpenings.h"
#include "../../../server/battles/ItemRoundEffects.h"
#include "../../../server/battles/ItemVictoryRewards.h"

/// The six combinations: how they are worn, and the one rule that each adds to its parts.
class NewCombinationsTest : public ReworkedArtifactFixture
{
protected:
	static ArtifactID item(const std::string & id) { return ArtifactID(ArtifactID::decode(id)); }
	static const CSpell * spell(const char * id) { return SpellID(SpellID::decode(id)).toSpell(); }

	void learn(const char * skill, int rank)
	{
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), rank, ChangeValueMode::ABSOLUTE);
	}

	/// The effect of a combination alone, without its parts.
	void grant(BonusType type, int value)
	{
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::ARTIFACT, value,
			BonusSourceID(item("new-horizons:homelandRegalia"))));
	}
};

TEST_F(NewCombinationsTest, EveryCombinationCanBeAssembledAndWorn)
{
	startGame();
	const std::map<std::string, ArtifactPosition> places{{"homelandRegalia", ArtifactPosition::SHOULDERS},
		{"marshalPanoply", ArtifactPosition::TORSO}, {"livingWall", ArtifactPosition::TORSO}, {"breakerHarness", ArtifactPosition::TORSO},
		{"fourElements", ArtifactPosition::MISC1}, {"nightVestments", ArtifactPosition::SHOULDERS}};
	for(const auto & [name, place] : places)
	{
		SCOPED_TRACE(name);
		const auto combined = item("new-horizons:" + name);
		ASSERT_TRUE(combined.hasValue());
		EXPECT_FALSE(LIBRARY->arth->legalArtifact(combined)) << "never found on a map";
		for(const auto * part : combined.toArtifact()->getConstituents())
			EXPECT_TRUE(vstd::contains(part->getPartOf(), combined.toArtifact()));
		giveArtifact(attackerSideHero, combined, place);
		size_t taken = 0;
		bool secondHand = false;
		for(const auto & [slot, info] : attackerSideHero->artifactsWorn)
			taken += slot < ArtifactPosition::MACH1 && info.locked;
		for(const auto * part : combined.toArtifact()->getConstituents())
			secondHand |= !part->getAlsoOccupied().empty();
		EXPECT_EQ(taken, combined.toArtifact()->getConstituents().size() - 1 + (secondHand ? 1 : 0));
		EXPECT_EQ(attackerSideHero->isPositionFree(ArtifactPosition::LEFT_HAND), !secondHand);
		gameState()->getMap().removeArtifactInstance(*attackerSideHero, place);
		EXPECT_TRUE(attackerSideHero->isPositionFree(ArtifactPosition::LEFT_HAND));
	}
}

TEST_F(NewCombinationsTest, RegaliaStrengthensOnlyTheSkillThatTheHeroHas)
{
	startGame();
	EXPECT_TRUE(homelandRegalia::effectTextID(*attackerSideHero).empty() || !homelandRegalia::worn(attackerSideHero));
	grant(BonusType::HOMELAND_REGALIA, 1);
	EXPECT_TRUE(homelandRegalia::worn(attackerSideHero));
	EXPECT_EQ(newHorizonsBloodrage::capForHero(attackerSideHero), 0) << "no Bloodrage, no ceiling";
	EXPECT_EQ(newHorizonsBloodrage::initialDamagePercent(attackerSideHero), 0);
	EXPECT_EQ(newHorizonsNecromancy::itemPercentagePoints(*attackerSideHero), 0);
	EXPECT_EQ(newHorizonsElementalTides::captureProfile(attackerSideHero).rank, 0);
}

TEST_F(NewCombinationsTest, RegaliaRaisesTheCeilingOfBloodrage)
{
	startGame();
	learn("new-horizons:bloodrage", 3);
	const auto ceiling = newHorizonsBloodrage::capForHero(attackerSideHero);
	grant(BonusType::HOMELAND_REGALIA, 1);
	EXPECT_EQ(newHorizonsBloodrage::capForHero(attackerSideHero), ceiling + 12);
	EXPECT_EQ(newHorizonsBloodrage::initialDamagePercent(attackerSideHero), newHorizonsBloodrage::incrementForRank(3));
	EXPECT_EQ(homelandRegalia::effectTextID(*attackerSideHero), "new-horizons.homelandRegalia.bloodrage");
	startBattle();
	EXPECT_TRUE(newHorizonsBloodrage::validSnapshot(battle()->getSide(BattleSide::ATTACKER)));
	EXPECT_EQ(battle()->getBloodrageCapPercent(BattleSide::ATTACKER), ceiling + 12);
}

TEST_F(NewCombinationsTest, RegaliaWidensTheGate)
{
	startGame();
	EXPECT_EQ(newHorizonsDemonicGating::summonedCount(*attackerSideHero, 100), 30);
	grant(BonusType::HOMELAND_REGALIA, 1);
	EXPECT_EQ(newHorizonsDemonicGating::summonedCount(*attackerSideHero, 100), 38);
}

TEST_F(NewCombinationsTest, RegaliaRaisesWightsAmongSkeletons)
{
	newHorizonsNecromancy::NecromancyResult raised;
	raised.active = raised.applied = true;
	raised.rank = 3;
	raised.skeletonsOffered = raised.skeletonsRaised = 48;
	raised.manaRecovered = 5;
	const auto better = newHorizonsNecromancy::withWights(raised);
	EXPECT_EQ(better.skeletonsRaised, 44);
	EXPECT_EQ(better.wightsRaised, 4);
	EXPECT_EQ(better.manaRecovered, 5);
	raised.skeletonsOffered = raised.skeletonsRaised = 9;
	EXPECT_EQ(newHorizonsNecromancy::withWights(raised).wightsRaised, 0);
}

TEST_F(NewCombinationsTest, RegaliaCarriesTheFirstTide)
{
	const auto creature = creatureByName("core:fireElemental");
	newHorizonsElementalTides::Profile plain;
	plain.rank = 3;
	auto regalia = plain;
	regalia.regalia = true;
	const auto damage = [&creature](const newHorizonsElementalTides::Profile & profile, int round)
	{
		int result = 0;
		for(const auto & bonus : newHorizonsElementalTides::roundBonuses(profile, creature, round))
			if(bonus.type == BonusType::GENERAL_DAMAGE_PREMY)
				result += bonus.val;
		return result;
	};
	EXPECT_EQ(damage(plain, 1), 50);
	EXPECT_EQ(damage(regalia, 1), 62);
	EXPECT_EQ(damage(plain, 2), 0);
	EXPECT_EQ(damage(regalia, 2), 62) << "the first tide stays beside the second";
	EXPECT_EQ(damage(regalia, 3), 0);
}

TEST_F(NewCombinationsTest, RegaliaStrengthensBeasts)
{
	startGame();
	startBattle();
	const auto * gnolls = own("core:gnoll");
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::BEAST_ABILITY, BonusSource::SECONDARY_SKILL, 100,
		BonusSourceID(), beastAbility::subtypeFor(beastAbility::Ability::CANNIBALISM)));
	EXPECT_EQ(beastAbility::scaled(*gnolls, beastAbility::Ability::CANNIBALISM, 30), 30);
	grant(BonusType::HOMELAND_REGALIA, 1);
	EXPECT_EQ(beastAbility::scaled(*gnolls, beastAbility::Ability::CANNIBALISM, 30), 36);

	learn("new-horizons:bulwarkOfTheMire", 1);
	BattleResult result;
	result.winner = BattleSide::ATTACKER;
	result.casualties[BattleSide::ATTACKER][creatureByName("core:gnoll")] = 47;
	result.casualties[BattleSide::ATTACKER][creatureByName("core:pikeman")] = 100;
	const auto back = itemVictoryRewards::beastsReturning(*attackerSideHero, result);
	ASSERT_EQ(back.size(), 1u);
	EXPECT_EQ(back.front().creature, creatureByName("core:gnoll"));
	EXPECT_EQ(back.front().count, 2);
}

TEST_F(NewCombinationsTest, FlankingGuardDoesNotAddUp)
{
	startGame();
	startBattle();
	const auto * men = own("core:swordsman");
	const auto resistance = [men]
	{
		return men->valOfBonuses(BonusType::RESISTANCE, resistance::subtypeFor(resistance::Kind::MELEE));
	};
	const auto before = resistance();
	itemRoundEffects::guardAfterFlanking(*gameHandler, *battle(), *men);
	itemRoundEffects::guardAfterFlanking(*gameHandler, *battle(), *men);
	EXPECT_EQ(resistance(), before + 500);
}

TEST_F(NewCombinationsTest, OnlyTheFirstOrderLasts)
{
	ASSERT_NO_FATAL_FAILURE(prepareCommands());
	EXPECT_FALSE(newHorizonsIronWill::mayCarry(attackerSideHero));
	grant(BonusType::FIRST_ORDER_LASTS, 1);
	ASSERT_TRUE(newHorizonsIronWill::firstOrderLasts(attackerSideHero));
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	EXPECT_TRUE(newHorizonsIronWill::firstOrderLasts(attackerSideHero)) << "a stance is no Order";
	advanceRound();
	ASSERT_TRUE(issue(HeroCommand::FEINT, battle()->battleActiveUnit()));
	EXPECT_FALSE(newHorizonsIronWill::firstOrderLasts(attackerSideHero));
	EXPECT_TRUE(newHorizonsIronWill::mayCarry(attackerSideHero)) << "the Order that stands stays valid";
	const auto order = battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::FEINT);
	ASSERT_TRUE(order);
	EXPECT_TRUE(order->ironWillLifetime);
	EXPECT_NO_THROW(advanceRound());
	EXPECT_TRUE(battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::FEINT));
}

TEST_F(NewCombinationsTest, WallRetaliatesMoreWhileHolding)
{
	startGame();
	startBattle();
	auto * men = own("core:swordsman");
	const auto before = men->counterAttacks.total();
	grant(BonusType::HOLDING_RETALIATIONS, 1);
	EXPECT_EQ(men->counterAttacks.total(), before);
	men->defending = true;
	EXPECT_EQ(men->counterAttacks.total(), before + 1);
	EXPECT_TRUE(men->holding());
}

TEST_F(NewCombinationsTest, HarnessFiresBeforeTheSiege)
{
	startGame(true);
	const auto towns = gameState()->getPlayerState(PlayerColor(1))->getTowns();
	ASSERT_EQ(towns.size(), 1u);
	startBattle(towns.front());
	const auto walls = [this]
	{
		int total = 0;
		for(int part = 0; part < static_cast<int>(EWallPart::PARTS_COUNT); ++part)
			total += static_cast<int>(battle()->getWallState(static_cast<EWallPart>(part)));
		return total;
	};
	const auto before = walls();
	itemOpenings::fireCatapult(*gameHandler, *battle(), BattleSide::ATTACKER, *attackerSideHero);
	EXPECT_EQ(walls(), before) << "without the Harness nothing happens";
	grant(BonusType::OPENING_CATAPULT, 1);
	itemOpenings::fireCatapult(*gameHandler, *battle(), BattleSide::DEFENDER, *attackerSideHero);
	EXPECT_EQ(walls(), before);
	for(int shot = 0; shot < 5 && walls() == before; ++shot) // a shot can miss
		itemOpenings::fireCatapult(*gameHandler, *battle(), BattleSide::ATTACKER, *attackerSideHero);
	EXPECT_LT(walls(), before);
}

TEST_F(NewCombinationsTest, AChangedElementIsStronger)
{
	startGame();
	startBattle();
	const auto bonusOf = [this](SpellDamageElement element) { return attackerSideHero->getElementalSpellDamageBonus(element); };
	itemRoundEffects::rememberElement(*gameHandler, *attackerSideHero, *spell("core:fireball"));
	EXPECT_EQ(bonusOf(SpellDamageElement::WATER), 0);
	grant(BonusType::CHANGED_ELEMENT_DAMAGE, 20);
	itemRoundEffects::rememberElement(*gameHandler, *attackerSideHero, *spell("core:fireball"));
	EXPECT_EQ(bonusOf(SpellDamageElement::FIRE), 0);
	EXPECT_EQ(bonusOf(SpellDamageElement::WATER), 20);
	EXPECT_EQ(bonusOf(SpellDamageElement::EARTH), 20);
	itemRoundEffects::rememberElement(*gameHandler, *attackerSideHero, *spell("core:haste"));
	EXPECT_EQ(bonusOf(SpellDamageElement::WATER), 20) << "a spell without an element changes nothing";
	itemRoundEffects::rememberElement(*gameHandler, *attackerSideHero, *spell("core:iceBolt"));
	EXPECT_EQ(bonusOf(SpellDamageElement::FIRE), 20);
	EXPECT_EQ(bonusOf(SpellDamageElement::WATER), 0);
}

TEST_F(NewCombinationsTest, ArtifactsTogetherHaveALimit)
{
	startGame();
	const auto before = attackerSideHero->getSiegeCapabilities();
	ASSERT_TRUE(before);
	grant(BonusType::SIEGE_RATING, 30);
	EXPECT_EQ(attackerSideHero->getSiegeCapabilities()->siegeRating, before->siegeRating + 30);
	grant(BonusType::SIEGE_RATING, 25);
	EXPECT_EQ(attackerSideHero->getSiegeCapabilities()->siegeRating, before->siegeRating + 40);

	const auto fire = [this](BonusSource source, int value)
	{
		attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::ELEMENTAL_SPELL_DAMAGE, source, value,
			BonusSourceID(), BonusSubtypeID(BonusCustomSubtype(static_cast<int32_t>(SpellDamageElement::FIRE)))));
		return attackerSideHero->getElementalSpellDamageBonus(SpellDamageElement::FIRE);
	};
	EXPECT_EQ(fire(BonusSource::ARTIFACT, 55), 55);
	EXPECT_EQ(fire(BonusSource::ARTIFACT, 25), 60);
	EXPECT_EQ(fire(BonusSource::SECONDARY_SKILL, 10), 70) << "what does not come from artifacts is not limited";
}

TEST_F(NewCombinationsTest, NightDoublesThePriceOfTheFirstEnemySpell)
{
	startGame();
	startBattle();
	const auto * slow = spell("core:slow");
	const auto price = battle()->battleGetSpellCost(slow, defenderSideHero);
	const auto own = battle()->battleGetSpellCost(slow, attackerSideHero);
	grant(BonusType::ENEMY_FIRST_SPELL_COST, 100);
	EXPECT_EQ(battle()->battleGetSpellCost(slow, defenderSideHero), 2 * price);
	EXPECT_EQ(battle()->battleGetSpellCost(slow, attackerSideHero), own);
}
