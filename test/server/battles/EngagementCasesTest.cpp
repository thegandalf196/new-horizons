/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/NewHorizonsArmorer.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/battle/NewHorizonsOffense.h"

/// Attacks the description must either follow exactly or report, with the reason, as not described.
class EngagementCasesTest : public engagementTest::EngagementForecastFixture
{
protected:
	/// Gives `hero` the skill at Expert with one perk of each rank, the last being `expert`.
	void learn(CGHeroInstance * hero, std::string_view skill, std::array<std::string_view, 3> perks)
	{
		const int id = SecondarySkill::decode(std::string(skill));
		ASSERT_GE(id, 0);
		for(const auto level : {MasteryLevel::BASIC, MasteryLevel::ADVANCED, MasteryLevel::EXPERT})
		{
			const std::string perk(perks.at(level - MasteryLevel::BASIC));
			hero->setSecSkillLevel(SecondarySkill(id), level, ChangeValueMode::ABSOLUTE);
			hero->applyPerkSelection({std::string(skill), perk});
			ASSERT_TRUE(hero->hasActivePerk(std::string(skill), perk));
		}
	}

	void learnArmorer(CGHeroInstance * hero, std::string_view expert)
	{
		learn(hero, newHorizonsCombatSkills::ARMORER_SKILL_ID,
			{newHorizonsCombatSkills::PAVISE_PERK_ID, newHorizonsCombatSkills::VETERAN_PERK_ID, expert});
	}

	static void grantUntil(CStack * stack, BonusType type, BonusDuration::Type duration)
	{
		stack->addNewBonus(std::make_shared<Bonus>(duration, type, BonusSource::SPELL_EFFECT, 0, BonusSourceID()));
	}

	/// The reason the melee description gives for not describing this attack.
	std::string meleeCause(Striker striker, Target target, const std::function<void(CStack *, CStack *)> & prepare)
	{
		auto [attacker, defender] = deploy(striker, target, 20, 20);
		prepare(attacker, defender);
		const auto cause = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}).unsupported;
		remove(attacker, defender);
		return cause;
	}

	void verifyRows(Striker striker, Target target)
	{
		for(const auto [attackers, defenders] : {std::pair{10, 30}, std::pair{20, 20}, std::pair{30, 10}, std::pair{50, 10}})
			for(int seedValue = 1; seedValue <= 20; ++seedValue)
			{
				SCOPED_TRACE(testing::Message() << attackers << " vs " << defenders << " seed " << seedValue);
				ASSERT_NO_FATAL_FAILURE(check(striker, target, attackers, defenders, seedValue));
			}
	}
};

TEST_F(EngagementCasesTest, AttacksAfterARealMoveAreDescribed)
{
	startGame();
	startBattle();
	beginCombat();
	// The Champion walks, charges and stands on two hexes; the Royal Griffin flies.
	for(const auto * name : {"core:champion", "core:royalGriffin"})
		for(int seedValue = 1; seedValue <= 20; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << name << " seed " << seedValue);
			ASSERT_NO_FATAL_FAILURE(checkMove(name, 10, 20, seedValue));
		}
}

TEST_F(EngagementCasesTest, AnAttackerKilledByTheAnswerMakesNoSecondBlow)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	{
		auto [attacker, defender] = deploy(Striker::DOUBLE, Target::PLAIN, 1, 60);
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		std::vector<engagement::BlowRole> roles;
		for(const auto & made : engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::MID).blows)
			roles.push_back(made.blow.role);
		using enum engagement::BlowRole;
		EXPECT_EQ(roles, (std::vector{PRIMARY, RETALIATION}));
		remove(attacker, defender);
	}
	for(int seedValue = 1; seedValue <= 20; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		ASSERT_NO_FATAL_FAILURE(check(Striker::DOUBLE, Target::PLAIN, 1, 60, seedValue));
	}
}

TEST_F(EngagementCasesTest, StateTheFirstHitEndsIsReportedNotDescribed)
{
	startGame();
	startBattle();
	beginCombat();
	EXPECT_EQ(meleeCause(Striker::SINGLE, Target::PLAIN, [](CStack *, CStack * defender)
	{
		grantUntil(defender, BonusType::NOT_ACTIVE, BonusDuration::UNTIL_BEING_ATTACKED);
		grantUntil(defender, BonusType::NO_RETALIATION, BonusDuration::UNTIL_BEING_ATTACKED);
	}), "an effect that ends when the stack is attacked") << "paralysed";
	EXPECT_EQ(meleeCause(Striker::SINGLE, Target::PLAIN, [](CStack *, CStack * defender)
	{
		grantUntil(defender, BonusType::NOT_ACTIVE, BonusDuration::UNTIL_BEING_ATTACKED);
		grantUntil(defender, BonusType::GENERAL_DAMAGE_REDUCTION, BonusDuration::UNTIL_BEING_ATTACKED);
	}), "an effect that ends when the stack is attacked") << "petrified";
	EXPECT_EQ(meleeCause(Striker::SINGLE, Target::PLAIN, [this](CStack *, CStack * defender)
	{
		defender->addNewBonus(std::make_shared<Bonus>(newHorizonsFrozen::makeFrozenMarker(BonusSourceID(), battle()->getRound())));
	}), "Frozen");
	EXPECT_EQ(meleeCause(Striker::DOUBLE, Target::PLAIN, [](CStack * attacker, CStack *)
	{
		grantUntil(attacker, BonusType::PRIMARY_SKILL, BonusDuration::UNTIL_ATTACK);
	}), "an effect that ends when the stack attacks");
}

TEST_F(EngagementCasesTest, BastionIsReportedNotDescribed)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learnArmorer(defenderSideHero, newHorizonsCombatSkills::BASTION_PERK_ID));
	startBattle();
	beginCombat();
	EXPECT_EQ(meleeCause(Striker::SINGLE, Target::PLAIN, [](CStack *, CStack * defender)
	{
		grantUntil(defender, BonusType::UNIT_DEFENDING, BonusDuration::STACK_GETS_TURN);
	}), "Bastion");
}

TEST_F(EngagementCasesTest, ArmorerLastStandOnEitherSideIsReportedNotDescribed)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learnArmorer(attackerSideHero, newHorizonsArmorer::LAST_STAND_PERK_ID));
	ASSERT_NO_FATAL_FAILURE(learnArmorer(defenderSideHero, newHorizonsArmorer::LAST_STAND_PERK_ID));
	startBattle();
	beginCombat();
	EXPECT_EQ(meleeCause(Striker::SINGLE, Target::PLAIN, [](CStack *, CStack *) {}), "Armorer Last Stand");
	battle()->consumeArmorerLastStand(BattleSide::ATTACKER);
	EXPECT_EQ(meleeCause(Striker::SINGLE, Target::PLAIN, [](CStack *, CStack *) {}), "Armorer Last Stand")
		<< "the defender's Last Stand alone";
}

TEST_F(EngagementCasesTest, NoQuarterTakesTheAnswerOfABadlyHurtTarget)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
		{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
	startBattle();
	beginCombat();
	for(const auto striker : {Striker::SINGLE, Striker::DOUBLE})
	{
		SCOPED_TRACE(testing::Message() << "striker " << static_cast<int>(striker));
		ASSERT_NO_FATAL_FAILURE(verifyRows(striker, Target::PLAIN));
	}
	// At their best, 50 Swordsmen leave 10 alive but below the threshold: no answer follows.
	auto [attacker, defender] = deploy(Striker::SINGLE, Target::PLAIN, 50, 10);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_EQ(description.blows.size(), 2u);
	const auto high = battle::engagement::walk(*battle(), description, *attacker, *defender, battle::engagement::Roll::HIGH);
	ASSERT_LT(high.dealt, defender->getAvailableHealth());
	ASSERT_TRUE(newHorizonsOffense::belowNoQuarterThreshold(defender->getAvailableHealth() - high.dealt,
		battle::getMaximumHealth(*defender))) << high.dealt << " of " << defender->getAvailableHealth();
	EXPECT_EQ(high.blows.size(), 1u) << "No Quarter left no retaliation";
	remove(attacker, defender);
}

TEST_F(EngagementCasesTest, CounterfireBesideARangedAnswerAndFirstStrike)
{
	startGame();
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	startBattle();
	beginCombat();
	for(const auto mark : {Mark::SHOOTS_BACK, Mark::SHOOTS_FIRST})
		for(int seedValue = 1; seedValue <= 20; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << "mark " << static_cast<int>(mark) << " seed " << seedValue);
			ASSERT_NO_FATAL_FAILURE(checkVolley(Shooter::DOUBLE, mark, 20, 20, seedValue));
		}
}
