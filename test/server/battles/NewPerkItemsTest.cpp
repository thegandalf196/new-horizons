/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../client/windows/NewHorizonsPerkAvailability.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/battle/resistance/ResistanceCollect.h"
#include "../../../lib/entities/hero/LentPerks.h"
#include "../../../lib/entities/hero/NewHorizonsFourOfferProgression.h"
#include "../../../lib/mapObjects/ItemDay.h"
#include "../../../lib/spells/ObstacleCasterProxy.h"
#include "../../../server/battles/ItemVictoryRewards.h"

/// Artifacts that lend a perk, and those that add Siege and Supply.
class NewPerkItemsTest : public ReworkedArtifactFixture
{
protected:
	static ArtifactID item(const char * id) { return ArtifactID(ArtifactID::decode(id)); }

	void learn(const char * skill, int rank)
	{
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), rank, ChangeValueMode::ABSOLUTE);
	}

	bool has(const char * skill, const char * perk) const { return attackerSideHero->hasActivePerk(std::string(skill), std::string(perk)); }

	void takeOff(ArtifactPosition slot) { gameState()->getMap().removeArtifactInstance(*attackerSideHero, slot); }
};

TEST_F(NewPerkItemsTest, AnItemLendsItsPerkToAHeroWithTheSkill)
{
	startGame();
	const auto executioner = [this] { return has("new-horizons:offense", "new-horizons:offense.executioner"); };
	const auto breakthrough = [this] { return has("new-horizons:offense", "new-horizons:offense.breakthrough"); };
	giveArtifact(attackerSideHero, item("new-horizons:headsmanMask"), ArtifactPosition::HEAD);
	EXPECT_FALSE(executioner()) << "no Offense, no perk";
	learn("new-horizons:offense", 1);
	EXPECT_TRUE(executioner());
	EXPECT_FALSE(attackerSideHero->getPerkState().hasSelection("new-horizons:offense", "new-horizons:offense.executioner"));
	EXPECT_EQ(newHorizonsLentPerks::workingOf(*attackerSideHero, "new-horizons:offense"),
		std::vector<std::string>{"new-horizons:offense.executioner"});
	EXPECT_TRUE(newHorizonsLentPerks::workingOf(*attackerSideHero, "new-horizons:armorer").empty());
	takeOff(ArtifactPosition::HEAD);
	EXPECT_FALSE(executioner());
	EXPECT_TRUE(newHorizonsLentPerks::workingOf(*attackerSideHero, "new-horizons:offense").empty());
	giveArtifact(attackerSideHero, item("new-horizons:threshingFlail"), ArtifactPosition::RIGHT_HAND);
	EXPECT_FALSE(breakthrough()) << "it needs Advanced Offense";
	EXPECT_TRUE(newHorizonsLentPerks::workingOf(*attackerSideHero, "new-horizons:offense").empty());
	learn("new-horizons:offense", 2);
	EXPECT_TRUE(breakthrough());
}

class LentPerkLearningTest : public NewPerkItemsTest
{
protected:
	const std::string spellcraft = "new-horizons:spellcraft";
	const std::string lent = "new-horizons:spellcraft.arcaneFocus";
	const std::string other = "new-horizons:spellcraft.concentration";

	/// Basic Spellcraft and no perk of it yet.
	void startWithSpellcraft()
	{
		startGame();
		learn("new-horizons:spellcraft", 1);
		ASSERT_EQ(learned(), 0);
	}

	void wearWand() { giveArtifact(attackerSideHero, item("new-horizons:hazelWand"), ArtifactPosition::RIGHT_HAND); }

	bool works(const std::string & perk) const { return attackerSideHero->hasActivePerk(spellcraft, perk); }

	std::ptrdiff_t learned() const
	{
		return std::ranges::count(attackerSideHero->getPerkState().getSelected(), spellcraft, &newHorizonsHeroes::PerkSelection::skillId);
	}

	/// What the perk browser calls available.
	std::vector<std::string> available() const
	{
		std::vector<std::string> result;
		const auto & state = attackerSideHero->getPerkState();
		for(const auto & perk : state.findSkill(spellcraft)->perks)
			if(newHorizonsPerkAvailability::evaluatePerk(state, spellcraft, 1, perk).status == newHorizonsPerkAvailability::Status::AVAILABLE)
				result.push_back(perk.id);
		return result;
	}

	/// What the next level can offer.
	std::vector<std::string> offered() const
	{
		std::vector<std::string> result;
		for(const auto & candidate : newHorizonsHeroes::fourOfferCandidates(*gameState(), *attackerSideHero))
			for(const auto & perk : candidate.perks)
				if(perk.selection.skillId == spellcraft)
					result.push_back(perk.selection.perkId);
		return result;
	}
};

TEST_F(LentPerkLearningTest, ALentPerkLeavesEveryBasicPerkToLearn)
{
	ASSERT_NO_FATAL_FAILURE(startWithSpellcraft());
	const auto availableBefore = available();
	const auto offeredBefore = offered();
	EXPECT_TRUE(vstd::contains(offeredBefore, lent));
	EXPECT_TRUE(vstd::contains(offeredBefore, other));

	wearWand();
	ASSERT_TRUE(works(lent));
	EXPECT_EQ(newHorizonsLentPerks::lendingItem(*attackerSideHero, lent), item("new-horizons:hazelWand"));
	EXPECT_EQ(newHorizonsLentPerks::lendingItem(*attackerSideHero, other), ArtifactID(ArtifactID::NONE));
	EXPECT_EQ(available(), availableBefore);
	EXPECT_EQ(offered(), offeredBefore);
	EXPECT_EQ(learned(), 0);
}

TEST_F(LentPerkLearningTest, AnotherPerkLearnedBesideALentOneStays)
{
	ASSERT_NO_FATAL_FAILURE(startWithSpellcraft());
	wearWand();
	attackerSideHero->applyPerkSelection({spellcraft, other});
	EXPECT_EQ(learned(), 1);
	EXPECT_TRUE(works(lent));
	EXPECT_TRUE(works(other));
	EXPECT_EQ(newHorizonsLentPerks::workingOf(*attackerSideHero, spellcraft), std::vector<std::string>{lent});
	const auto offeredWithWand = offered();
	takeOff(ArtifactPosition::RIGHT_HAND);
	EXPECT_FALSE(works(lent)) << "only the wand lent it";
	EXPECT_TRUE(works(other));
	EXPECT_EQ(offered(), offeredWithWand) << "the wand changes nothing in what comes next";
}

TEST_F(LentPerkLearningTest, TheLentPerkItselfCanBeLearned)
{
	ASSERT_NO_FATAL_FAILURE(startWithSpellcraft());
	wearWand();
	attackerSideHero->applyPerkSelection({spellcraft, lent});
	EXPECT_EQ(learned(), 1);
	EXPECT_TRUE(newHorizonsLentPerks::workingOf(*attackerSideHero, spellcraft).empty()) << "a learned perk is not shown as lent";
	takeOff(ArtifactPosition::RIGHT_HAND);
	EXPECT_TRUE(works(lent)) << "now the hero knows it";
}

TEST_F(NewPerkItemsTest, ThePerkOfTheSandalsBeginsAtDawn)
{
	startGame();
	learn("new-horizons:learning", 1);
	newHorizonsItemDay::beginDay(*attackerSideHero);
	giveArtifact(attackerSideHero, item("new-horizons:pilgrimSandals"), ArtifactPosition::FEET);
	EXPECT_EQ(has("new-horizons:learning", "new-horizons:learning.historian"), !attackerSideHero->usesNewHorizonsMovement());
	newHorizonsItemDay::beginDay(*attackerSideHero);
	EXPECT_TRUE(has("new-horizons:learning", "new-horizons:learning.historian"));
}

TEST_F(NewPerkItemsTest, ThePrismLendsOneChosenPerkForAWeek)
{
	startGame();
	const std::string offense = "new-horizons:offense";
	const std::string first = "new-horizons:offense.executioner";
	const std::string second = "new-horizons:offense.shockAssault";
	learn("new-horizons:offense", 2);
	giveArtifact(attackerSideHero, item("new-horizons:splitlightPrism"), ArtifactPosition::LEFT_HAND);
	EXPECT_TRUE(newHorizonsLentPerks::choices(*attackerSideHero).empty()) << "only Skills at Expert rank";
	learn("new-horizons:offense", 3);
	EXPECT_EQ(newHorizonsLentPerks::choosingItem(*attackerSideHero), item("new-horizons:splitlightPrism"));
	EXPECT_TRUE(newHorizonsLentPerks::isChoice(*attackerSideHero, first));
	EXPECT_FALSE(newHorizonsLentPerks::isChoice(*attackerSideHero, "new-horizons:offense.breakthrough")) << "only Basic perks";

	attackerSideHero->addNewBonus(std::make_shared<Bonus>(newHorizonsLentPerks::chosenPerk(first)));
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(newHorizonsLentPerks::choiceSpent()));
	EXPECT_TRUE(attackerSideHero->hasActivePerk(offense, first));
	EXPECT_FALSE(newHorizonsLentPerks::mayChoose(*attackerSideHero));
	attackerSideHero->reduceBonusDurations(Bonus::OneWeek);
	EXPECT_TRUE(attackerSideHero->hasActivePerk(offense, first)) << "the old choice stays until the hero makes a new one";
	EXPECT_TRUE(newHorizonsLentPerks::isChoice(*attackerSideHero, second));
	EXPECT_FALSE(newHorizonsLentPerks::isChoice(*attackerSideHero, first));
	takeOff(ArtifactPosition::LEFT_HAND);
	EXPECT_FALSE(attackerSideHero->hasActivePerk(offense, first)) << "no prism, no perk";
}

TEST_F(NewPerkItemsTest, MaskAndMaulChooseTheirTargets)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:headsmanMask", ArtifactPosition::HEAD));
	const auto * hunter = own("core:pikeman");
	auto * whole = enemy("core:ogre");
	auto * depleted = enemy("core:ogre", 1);
	const auto before = damage(hunter, depleted);
	EXPECT_EQ(before, damage(hunter, whole));
	int64_t loss = int64_t{depleted->getMaxHealth()} * 51;
	depleted->damage(loss);
	EXPECT_NEAR(percentMore(damage(hunter, depleted), before), 5, 0.5);
}

TEST_F(NewPerkItemsTest, FlailReachesAroundTheShield)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:threshingFlail", ArtifactPosition::RIGHT_HAND));
	const auto * hunter = own("core:pikeman");
	auto * target = enemy("core:ogre");
	const auto before = damage(hunter, target);
	target->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE, BonusSource::OTHER, 2000,
		BonusSourceID(), resistance::subtypeFor(resistance::Kind::MELEE)));
	EXPECT_NEAR(percentMore(damage(hunter, target), before), -15, 0.5);
}

TEST_F(NewPerkItemsTest, PauldronShieldsFromTowersAndMoat)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:breachPauldron", ArtifactPosition::SHOULDERS));
	const auto * mine = own("core:ogre");
	const auto * other = enemy("core:ogre");
	const auto * tower = addStack(BattleSide::DEFENDER, CreatureID::ARROW_TOWERS, BattleHex(rightHex), 1);
	const auto * towerOfMine = addStack(BattleSide::ATTACKER, CreatureID::ARROW_TOWERS, BattleHex(leftHex), 1);
	const auto shot = [this](const CStack * from, const CStack * target)
	{
		BattleAttackInfo info(from, target, 0, true);
		info.sampledBaseDamage = 1000;
		return battle()->calculateDmgRange(info).damage.max;
	};
	EXPECT_NEAR(percentMore(shot(tower, mine), shot(towerOfMine, other)), -20, 1);

	SpellCreatedObstacle moat;
	moat.obstacleType = CObstacleInstance::MOAT;
	const SpellID trigger(SpellID::decode("core:castleMoatTrigger"));
	moat.ID = trigger.getNum();
	moat.trigger = trigger;
	moat.minimalDamage = 100;
	const spells::ObstacleCasterProxy proxy(PlayerColor(1), nullptr, moat);
	EXPECT_EQ(proxy.getSpellBonus(trigger.toSpell(), 0, mine), 80);
	EXPECT_EQ(proxy.getSpellBonus(trigger.toSpell(), 0, other), 100);
}

TEST_F(NewPerkItemsTest, TheFirstSpellOfTheWandIsCheaper)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:hazelWand", ArtifactPosition::RIGHT_HAND));
	const auto * slow = SpellID(SpellID::SLOW).toSpell();
	const auto price = battle()->battleGetSpellCost(slow, attackerSideHero);
	takeOff(ArtifactPosition::RIGHT_HAND);
	EXPECT_EQ(battle()->battleGetSpellCost(slow, attackerSideHero), price + 2);
}

TEST_F(NewPerkItemsTest, IronBandHelpsTheMachines)
{
	startGame();
	const auto before = attackerSideHero->getSiegeCapabilities();
	ASSERT_TRUE(before);
	giveArtifact(attackerSideHero, item("new-horizons:smithIronBand"), ArtifactPosition::RIGHT_RING);
	const auto after = attackerSideHero->getSiegeCapabilities();
	EXPECT_EQ(after->siegeRating, before->siegeRating + 10);
	EXPECT_EQ(after->supplyRating, before->supplyRating + 10);
}

TEST_F(NewPerkItemsTest, HerbsBringBackTheSmallOnes)
{
	startGame();
	giveArtifact(attackerSideHero, item("new-horizons:herbalistBasket"), ArtifactPosition::LEFT_HAND);
	BattleResult result;
	result.winner = BattleSide::ATTACKER;
	result.casualties[BattleSide::ATTACKER] = {{creatureByName("core:pikeman"), 50}, {creatureByName("core:griffin"), 19}, {creatureByName("core:angel"), 40}};
	const auto returned = itemVictoryRewards::smallOnesReturning(*attackerSideHero, result);
	ASSERT_EQ(returned.size(), 1u);
	EXPECT_EQ(returned.front().creature, creatureByName("core:pikeman"));
	EXPECT_EQ(returned.front().count, 2);
}

TEST_F(NewPerkItemsTest, TheOathForbidsFlight)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:oathTorque", ArtifactPosition::NECK));
	EXPECT_FALSE(battle()->battleCanFlee(PlayerColor(0)));
	EXPECT_EQ(own("core:pikeman")->valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY), 3);
}
