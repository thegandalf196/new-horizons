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

	/// Formation Fighting needs a neighbour, so a lone stack keeps its damage; Veteran would
	/// heal the defender when it next acts, after the attack the forecast covers.
	void learnArmorer(CGHeroInstance * hero, std::string_view expert)
	{
		learn(hero, newHorizonsCombatSkills::ARMORER_SKILL_ID,
			{newHorizonsCombatSkills::PAVISE_PERK_ID, newHorizonsCombatSkills::FORMATION_FIGHTING_PERK_ID, expert});
	}

	static void grantUntil(CStack * stack, BonusType type, BonusDuration::Type duration, int value = 0,
		BonusSubtypeID subtype = BonusSubtypeID())
	{
		stack->addNewBonus(std::make_shared<Bonus>(duration, type, BonusSource::SPELL_EFFECT, value, BonusSourceID(), subtype));
	}

	using Prepare = std::function<void(CStack *, CStack *)>;

	/// `attacker` strikes `defender` in melee, row by row and seed by seed, compared with the server.
	void verifyPair(const char * attackerName, const char * defenderName, std::initializer_list<std::pair<int, int>> rows)
	{
		for(const auto [attackers, defenders] : rows)
			for(int seedValue = 1; seedValue <= 20; ++seedValue)
			{
				SCOPED_TRACE(testing::Message() << attackerName << " " << attackers << " vs " << defenderName << " "
					<< defenders << " seed " << seedValue);
				auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(attackerName), BattleHex(5, 5), attackers);
				auto * defender = addStack(BattleSide::DEFENDER, creatureByName(defenderName), BattleHex(6, 5), defenders);
				ASSERT_TRUE(attacker && defender);
				calm(attacker, defender);
				ASSERT_NO_FATAL_FAILURE(verify(battle::engagement::meleeEngagement(*battle(), *attacker, *defender,
					{attacker->getPosition()}), attacker, defender, seedValue,
					[&] { return attack(attacker, defender->getPosition()); }));
			}
	}

	/// Rows of attacks, each prepared by `prepare` and compared with the server's resolution.
	void verifyRows(Striker striker, Target target, const Prepare & prepare = {},
		std::initializer_list<std::pair<int, int>> rows = {{10, 30}, {20, 20}, {30, 10}, {50, 10}})
	{
		for(const auto [attackers, defenders] : rows)
			for(int seedValue = 1; seedValue <= 20; ++seedValue)
			{
				SCOPED_TRACE(testing::Message() << attackers << " vs " << defenders << " seed " << seedValue);
				auto [attacker, defender] = deploy(striker, target, attackers, defenders);
				ASSERT_TRUE(attacker && defender);
				if(prepare)
					prepare(attacker, defender);
				ASSERT_NO_FATAL_FAILURE(verify(battle::engagement::meleeEngagement(*battle(), *attacker, *defender,
					{attacker->getPosition()}), attacker, defender, seedValue,
					[&] { return attack(attacker, defender->getPosition()); }));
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

TEST_F(EngagementCasesTest, StateTheFirstHitEndsIsFollowed)
{
	startGame();
	startBattle();
	beginCombat();
	const auto through = static_cast<BonusDuration::Type>(BonusDuration::UNTIL_BEING_ATTACKED | BonusDuration::N_TURNS);
	{
		SCOPED_TRACE("paralysed: no answer to the first blow, an answer once it ends");
		verifyRows(Striker::DOUBLE, Target::PLAIN, [&](CStack *, CStack * defender)
		{
			grantUntil(defender, BonusType::NOT_ACTIVE, through);
			grantUntil(defender, BonusType::NO_RETALIATION, through);
		});
	}
	{
		SCOPED_TRACE("petrified: the first blow halved, the second whole");
		verifyRows(Striker::DOUBLE, Target::PLAIN, [&](CStack *, CStack * defender)
		{
			grantUntil(defender, BonusType::NOT_ACTIVE, through);
			grantUntil(defender, BonusType::GENERAL_DAMAGE_REDUCTION, through, 50);
		});
	}
	{
		SCOPED_TRACE("Frozen: Shatter on the first blow, no answer, the second blow plain");
		verifyRows(Striker::DOUBLE, Target::PLAIN, [this](CStack *, CStack * defender)
		{
			defender->addNewBonus(std::make_shared<Bonus>(newHorizonsFrozen::makeFrozenMarker(BonusSourceID(), battle()->getRound())));
		});
	}
	{
		SCOPED_TRACE("an Attack bonus that ends with the first blow");
		verifyRows(Striker::DOUBLE, Target::PLAIN, [](CStack * attacker, CStack *)
		{
			grantUntil(attacker, BonusType::PRIMARY_SKILL, BonusDuration::UNTIL_ATTACK, 20, BonusSubtypeID(PrimarySkill::ATTACK));
		});
	}
	{
		SCOPED_TRACE("a Defense bonus the defender keeps until it is hurt");
		verifyRows(Striker::DOUBLE, Target::PLAIN, [](CStack *, CStack * defender)
		{
			grantUntil(defender, BonusType::PRIMARY_SKILL, BonusDuration::UNTIL_BEING_ATTACKED, 20, BonusSubtypeID(PrimarySkill::DEFENSE));
		});
	}
}

TEST_F(EngagementCasesTest, BastionSoftensOnlyTheFirstBlow)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learnArmorer(defenderSideHero, newHorizonsCombatSkills::BASTION_PERK_ID));
	startBattle();
	beginCombat();
	verifyRows(Striker::DOUBLE, Target::PLAIN, [](CStack *, CStack * defender)
	{
		defender->addNewBonus(std::make_shared<Bonus>(BonusDuration::STACK_GETS_TURN, BonusType::UNIT_DEFENDING,
			BonusSource::OTHER, 0, BonusSourceID()));
	});
}

TEST_F(EngagementCasesTest, ArmorerLastStandOnEitherSide)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learnArmorer(attackerSideHero, newHorizonsArmorer::LAST_STAND_PERK_ID));
	ASSERT_NO_FATAL_FAILURE(learnArmorer(defenderSideHero, newHorizonsArmorer::LAST_STAND_PERK_ID));
	startBattle();
	beginCombat();
	// Each attack starts with both sides' Last Stand unspent.
	const auto unspent = [this](CStack *, CStack *)
	{
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			battle()->getSide(side).armorerLastStandUsed = false;
	};
	// The defender's saves its last creature from the first blow; the second blow kills it.
	verifyRows(Striker::DOUBLE, Target::PLAIN, unspent, {{50, 2}, {60, 3}});
	// The attacker's saves it from the answer and ends its activation: no second blow.
	verifyRows(Striker::DOUBLE, Target::PLAIN, unspent, {{1, 60}, {2, 60}});
	auto [attacker, defender] = deploy(Striker::DOUBLE, Target::PLAIN, 1, 60);
	unspent(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	const auto high = battle::engagement::walk(*battle(), description, *attacker, *defender, battle::engagement::Roll::HIGH);
	ASSERT_EQ(high.blows.size(), 2u) << "the first blow and the answer";
	EXPECT_EQ(high.lost, 0) << "one Crusader left at 1 HP";
	remove(attacker, defender);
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

TEST_F(EngagementCasesTest, ChancesAfterAHitAreSpanned)
{
	startGame();
	startBattle();
	beginCombat();
	// Blind, a curse, a paralysis and Freezing Touch can each cancel or soften the answer;
	// a thunderbolt adds damage of its own.
	for(const auto * name : {"core:unicorn", "core:blackKnight", "core:scorpicore", "core:iceElemental", "core:thunderbird"})
		verifyPair(name, "core:swordsman", {{5, 20}, {10, 10}});
	// The answer's chance: the Unicorns blind the stack that struck them.
	verifyPair("core:swordsman", "core:unicorn", {{20, 5}});
	// The answer can miss only when Blind lands, so the range of damage taken names it.
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:unicorn"), BattleHex(5, 5), 5);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	calm(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	const auto shown = battle::engagement::forecast(*battle(), description, *attacker, *defender);
	EXPECT_EQ(shown.takenEffect, SpellID(SpellID::BLIND).toSpell()->getNameTranslated()) << "Blind spares the Unicorns the answer";
	EXPECT_EQ(shown.takenTop, battle::engagement::Chance::NONE);
	remove(attacker, defender);
}

TEST_F(EngagementCasesTest, FerocityStrikesAgainOnceTheBlowsKill)
{
	startGame();
	startBattle();
	beginCombat();
	// One extra blow once a creature died, two for a stack that already strikes twice;
	// a lone attacker may kill nothing and strike only once.
	const auto ferocious = [](int extra)
	{
		return [extra](CStack * attacker, CStack *) { grant(attacker, BonusType::FEROCITY, extra); };
	};
	verifyRows(Striker::SINGLE, Target::PLAIN, ferocious(1), {{1, 30}, {10, 30}, {30, 10}});
	verifyRows(Striker::DOUBLE, Target::PLAIN, ferocious(2), {{1, 30}, {20, 20}});
}
