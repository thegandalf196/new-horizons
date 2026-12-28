/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/battle/NewHorizonsElementalTides.h"
#include "../../../lib/battle/NewHorizonsRunningStart.h"
#include "../../../lib/battle/ProjectedBattleWorldArena.h"
#include "../../../lib/spells/NewHorizonsTimedBuffMagnitude.h"

/// Speed is how far a creature moves, Initiative is when it acts. Each creature has both.
class OwnInitiativeTest : public ReworkedArtifactFixture
{
protected:
	static size_t ownValues(const CCreature & creature)
	{
		return std::ranges::count_if(creature.getExportedBonusList(), [](const auto & bonus)
		{
			return bonus->type == BonusType::STACKS_INITIATIVE_BASE && bonus->source == BonusSource::CREATURE_ABILITY;
		});
	}

	bool actsBefore(const CStack * first, const CStack * second) const
	{
		std::vector<battle::Units> order;
		battle()->battleGetTurnOrder(order, 100, 1);
		for(const auto & turn : order)
			for(const auto * unit : turn)
			{
				if(unit->unitId() == first->unitId())
					return true;
				if(unit->unitId() == second->unitId())
					return false;
			}
		return false;
	}

	/// The copy of the battle that the computer plans with must give the same numbers.
	void expectSameForecast(const CStack * stack) const
	{
		battle::ProjectedBattleWorldArena arena(*battle());
		const auto * planned = arena.findUnit(stack->unitId());
		ASSERT_NE(planned, nullptr);
		EXPECT_EQ(planned->getInitiative(), stack->getInitiative());
		EXPECT_EQ(planned->getMovementRange(), stack->getMovementRange());
	}

	void give(CStack * stack, BonusType type, int value, BonusSource source)
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, type, source, value, BonusSourceID()));
	}
};

TEST_F(OwnInitiativeTest, EveryCreatureHasOneValueOfItsOwn)
{
	for(const auto & creature : LIBRARY->creh->objects)
		if(creature)
			EXPECT_EQ(ownValues(*creature), 1u) << creature->getJsonKey();
	for(const char * copied : {"core:pikeman", "core:genie", "new-horizons:faerie"})
		EXPECT_EQ(creatureByName(copied).toCreature()->getBaseInitiative(), creatureByName(copied).toCreature()->getBaseSpeed()) << copied;
	EXPECT_EQ(creatureByName("core:archMage").toCreature()->getBaseSpeed(), 5);
	EXPECT_EQ(creatureByName("core:archMage").toCreature()->getBaseInitiative(), 7);
}

TEST_F(OwnInitiativeTest, OnlyCreaturesWithAnAuthoredValueDifferFromTheirSpeed)
{
	const std::set<std::string> authored = {"core:airElemental", "core:stormElemental", "core:waterElemental", "core:iceElemental",
		"core:fireElemental", "core:energyElemental", "core:earthElemental", "core:magmaElemental", "new-horizons:wisp",
		"new-horizons:wispUpgrade", "core:archMage", "core:firstAidTent"};
	std::set<std::string> different;
	for(const auto & creature : LIBRARY->creh->objects)
		if(creature && creature->getBaseInitiative() != creature->getBaseSpeed())
			different.insert(creature->getJsonKey());
	EXPECT_EQ(different, authored);
}

TEST_F(OwnInitiativeTest, HornOfTheFirstChargeGivesReachAndNoEarlierTurn)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:firstChargeHorn", ArtifactPosition::LEFT_HAND));
	beginCombat();
	const auto * charging = own("core:pikeman");
	const auto * waiting = enemy("core:pikeman");
	const auto * quicker = enemy("core:halberdier", 2);
	EXPECT_EQ(charging->getMovementRange(), waiting->getMovementRange() + 2);
	EXPECT_EQ(charging->getInitiative(), waiting->getInitiative());
	ASSERT_GT(charging->getMovementRange(), quicker->getMovementRange());
	EXPECT_TRUE(actsBefore(quicker, charging));
	expectSameForecast(charging);
}

TEST_F(OwnInitiativeTest, FeatheredSkyCowlHurriesEveryFlyer)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("new-horizons:skyCowl", ArtifactPosition::HEAD));
	for(const char * flyer : {"core:harpy", "core:griffin"}) // a copied Initiative and one from the data
	{
		EXPECT_EQ(own(flyer)->getInitiative(), enemy(flyer)->getInitiative() + 1) << flyer;
		EXPECT_EQ(own(flyer)->getMovementRange(), enemy(flyer)->getMovementRange()) << flyer;
	}
	EXPECT_EQ(own("core:pikeman", 2)->getInitiative(), enemy("core:pikeman", 2)->getInitiative());
}

TEST_F(OwnInitiativeTest, SpeedOfSpellsAndSpecialtiesLeavesTheOrderAlone)
{
	startGame();
	startBattle();
	auto * runner = own("core:pikeman");
	const auto * quicker = enemy("core:halberdier");
	const auto movement = runner->getMovementRange();
	const auto initiative = runner->getInitiative();
	give(runner, BonusType::STACKS_SPEED, 5, BonusSource::SPELL_EFFECT);
	EXPECT_EQ(runner->getMovementRange(), movement + 5);
	give(runner, BonusType::STACKS_SPEED, 2, BonusSource::HERO_SPECIAL);
	EXPECT_EQ(runner->getMovementRange(), movement + 7);
	EXPECT_EQ(runner->getInitiative(), initiative);
	EXPECT_EQ(runner->getInitiative(1), initiative);
	EXPECT_TRUE(actsBefore(quicker, runner));
	expectSameForecast(runner);

	give(runner, BonusType::STACKS_INITIATIVE_FLAT, 2, BonusSource::OTHER);
	EXPECT_EQ(runner->getMovementRange(), movement + 7);
	EXPECT_EQ(runner->getInitiative(), initiative + 2);
	EXPECT_TRUE(actsBefore(runner, quicker));
	expectSameForecast(runner);
}

TEST_F(OwnInitiativeTest, HasteGivesReachAndNoEarlierTurn)
{
	const auto * haste = SpellID(SpellID::HASTE).toSpell();
	ASSERT_NE(haste, nullptr);
	const auto speed = newHorizonsMagic::configuredAdditiveTimedValue(*haste, 3, BonusType::STACKS_SPEED);
	ASSERT_TRUE(speed);
	ASSERT_GT(*speed, 1);
	EXPECT_FALSE(newHorizonsMagic::configuredAdditiveTimedValue(*haste, 3, BonusType::STACKS_INITIATIVE));
	EXPECT_FALSE(newHorizonsMagic::configuredAdditiveTimedValue(*haste, 3, BonusType::STACKS_INITIATIVE_FLAT));
	startGame();
	startBattle();
	auto * hasted = own("core:pikeman");
	const auto * quicker = enemy("core:halberdier");
	const auto initiative = hasted->getInitiative();
	hasted->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_SPEED,
		BonusSource::SPELL_EFFECT, static_cast<int>(*speed), BonusSourceID(SpellID(SpellID::HASTE))));
	EXPECT_GT(hasted->getMovementRange(), quicker->getMovementRange());
	EXPECT_EQ(hasted->getInitiative(), initiative);
	EXPECT_TRUE(actsBefore(quicker, hasted));
	expectSameForecast(hasted);
}

TEST_F(OwnInitiativeTest, SlowNamesInitiativeAndDelaysTheTurn)
{
	startGame();
	attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 100, ChangeValueMode::ABSOLUTE);
	startBattle();
	const auto * steady = own("core:pikeman");
	auto * slowed = enemy("core:halberdier");
	const auto * first = own("core:archangel", 2);
	beginCombat(); // a spell needs a round to be cast in
	ASSERT_EQ(battle()->battleActiveUnit(), first);
	ASSERT_TRUE(actsBefore(slowed, steady));
	const auto movement = slowed->getMovementRange();
	const auto initiative = slowed->getInitiative();
	castFreely("core:slow", attackerSideHero, slowed);
	EXPECT_LT(slowed->getMovementRange(), movement);
	EXPECT_LT(slowed->getInitiative(), initiative);
	EXPECT_TRUE(actsBefore(steady, slowed));
	expectSameForecast(slowed);
}

TEST_F(OwnInitiativeTest, EffectsOnBothStatisticsCountOnce)
{
	startGame();
	startBattle();
	const int base = creatureByName("core:cavalier").toCreature()->getBaseInitiative();
	ASSERT_EQ(base, creatureByName("core:cavalier").toCreature()->getBaseSpeed());

	auto * drenched = own("core:cavalier");
	for(auto & bonus : newHorizonsElementalTides::slowBonuses(20))
		drenched->addNewBonus(std::make_shared<Bonus>(std::move(bonus)));
	EXPECT_EQ(drenched->getInitiative(), base * 80 / 100);

	auto * lifted = own("core:cavalier", 2);
	newHorizonsElementalTides::Profile profile;
	profile.rank = 3;
	for(auto & bonus : newHorizonsElementalTides::roundBonuses(profile, creatureByName("core:airElemental"), 2))
		lifted->addNewBonus(std::make_shared<Bonus>(std::move(bonus)));
	EXPECT_EQ(lifted->getInitiative(), base * 150 / 100);

	auto * started = own("core:cavalier", 3);
	auto side = battle()->getSide(BattleSide::ATTACKER);
	side.runningStartSpeed = 4;
	side.runningStartInitiativePercent = 20;
	const auto movement = started->getMovementRange();
	newHorizonsRunningStart::apply(*started, side);
	EXPECT_EQ(started->getMovementRange(), movement + 4);
	EXPECT_EQ(started->getInitiative(), base * 120 / 100);
}
