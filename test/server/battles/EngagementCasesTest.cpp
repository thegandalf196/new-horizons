/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/NewHorizonsArmorer.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/battle/engagement/EngagementAfterHit.h"
#include "../../../lib/battle/engagement/EngagementCache.h"
#include "../../../lib/spells/CSpell.h"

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
	void verifyPair(const char * attackerName, const char * defenderName, std::initializer_list<std::pair<int, int>> rows,
		const Prepare & prepare = {})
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
				if(prepare)
					prepare(attacker, defender);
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
	// a thunderbolt adds damage of its own. Over the seeds, each lands at least once.
	for(const auto * name : {"core:unicorn", "core:blackKnight", "core:scorpicore", "core:iceElemental", "core:thunderbird"})
	{
		afterHitLandings = 0;
		verifyPair(name, "core:swordsman", {{5, 20}, {10, 10}});
		// Freezing Touch rolls only under the rules that define it.
		if(std::string_view(name) != "core:iceElemental" || newHorizonsFrozen::enabled(battle()->getMagicRules()))
			EXPECT_GT(afterHitLandings, 0) << name;
	}
	// The answer's chance: the Unicorns blind the stack that struck them.
	afterHitLandings = 0;
	verifyPair("core:swordsman", "core:unicorn", {{20, 5}});
	EXPECT_GT(afterHitLandings, 0);
	// Magic Resistance shortens what lands; Blind still spares the Unicorns the answer.
	verifyPair("core:unicorn", "core:swordsman", {{5, 20}}, [](CStack *, CStack * defender)
	{
		grant(defender, BonusType::MAGIC_RESISTANCE, 40);
	});
	// The same chances after a real move.
	for(int seedValue = 1; seedValue <= 20; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "moving Unicorns, seed " << seedValue);
		ASSERT_NO_FATAL_FAILURE(checkMove("core:unicorn", 10, 20, seedValue));
	}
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

TEST_F(EngagementCasesTest, SpellDamageAfterAHitEndsWhatDamageEnds)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	// A Swordsman's might that the first indirect damage ends: the thunderbolt takes it.
	const auto mighty = [](CStack *, CStack * defender)
	{
		grantUntil(defender, BonusType::PRIMARY_SKILL, BonusDuration::UNTIL_TAKING_INDIRECT_DAMAGE, 30,
			BonusSubtypeID(PrimarySkill::ATTACK));
	};
	verifyPair("core:thunderbird", "core:swordsman", {{5, 20}}, mighty);
	const auto taken = [&](bool might, uint32_t landing)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:thunderbird"), BattleHex(5, 5), 5);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		calm(attacker, defender);
		if(might)
			mighty(attacker, defender);
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		EXPECT_TRUE(description.supported()) << description.unsupported;
		const auto result = engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::LOW, true, landing);
		remove(attacker, defender);
		return result.taken;
	};
	EXPECT_GT(taken(true, 0), taken(false, 0)) << "the might strengthens the answer";
	EXPECT_EQ(taken(true, 1), taken(false, 1)) << "the thunderbolt ended it";
}

TEST_F(EngagementCasesTest, CertainEffectsLandInEveryWalk)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	// The Rust Dragons' acid always lands and softens their second blow.
	const auto twice = [](CStack * attacker, CStack *) { grant(attacker, BonusType::ADDITIONAL_ATTACK); };
	verifyPair("core:rustDragon", "core:swordsman", {{2, 40}, {4, 30}}, twice);
	// A Blind that always lands takes the answer in every walk, the middle one too, with no note.
	const auto blinding = [](CStack * attacker, CStack *)
	{
		grant(attacker, BonusType::SPELL_AFTER_ATTACK, 100, BonusSubtypeID(SpellID(SpellID::BLIND)));
	};
	verifyPair("core:swordsman", "core:swordsman", {{10, 20}}, blinding);
	// Blind cast without a level halves the answer.
	const auto middle = [&](bool blind)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		calm(attacker, defender);
		if(blind)
			blinding(attacker, defender);
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		EXPECT_TRUE(description.supported()) << description.unsupported;
		if(blind)
		{
			EXPECT_EQ(description.afterHit[0].size(), 1u);
			EXPECT_TRUE(!description.afterHit[0].empty() && description.afterHit[0].front().certain);
			const auto shown = engagement::forecast(*battle(), description, *attacker, *defender);
			EXPECT_TRUE(shown.dealtEffect.empty() && shown.takenEffect.empty()) << shown.dealtEffect << shown.takenEffect;
		}
		const auto taken = engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::MID).taken;
		remove(attacker, defender);
		return taken;
	};
	EXPECT_LT(middle(true), middle(false));
}

TEST_F(EngagementCasesTest, ARepeatedEffectRefreshesWithoutStacking)
{
	startGame();
	startBattle();
	beginCombat();
	// A second Rust Dragon attack finds the acid of the first one on the Swordsmen.
	for(int seedValue = 1; seedValue <= 20; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:rustDragon"), BattleHex(5, 5), 2);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 40);
		calm(attacker, defender);
		gameHandler->randomizer->setSeed(seedValue);
		ASSERT_TRUE(attack(attacker, defender->getPosition()));
		ASSERT_TRUE(attacker->alive() && defender->alive());
		spend(defender, [](battle::CUnitState & state) { state.counterAttacks.reset(); });
		ASSERT_NO_FATAL_FAILURE(verify(battle::engagement::meleeEngagement(*battle(), *attacker, *defender,
			{attacker->getPosition()}), attacker, defender, seedValue, [&] { return attack(attacker, defender->getPosition()); }));
	}
}

TEST_F(EngagementCasesTest, DefiantKeepsTheAnswerNoQuarterWouldTake)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
		{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsArmorer::SKILL_ID,
		{newHorizonsCombatSkills::PAVISE_PERK_ID, "new-horizons:armorer.defiant", newHorizonsCombatSkills::BASTION_PERK_ID}));
	startBattle();
	beginCombat();
	const auto unspent = [this](CStack *, CStack *)
	{
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			battle()->getSide(side).armorerDefiant = {};
	};
	verifyRows(Striker::SINGLE, Target::PLAIN, unspent);
	auto [attacker, defender] = deploy(Striker::SINGLE, Target::PLAIN, 50, 10);
	unspent(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	const auto high = battle::engagement::walk(*battle(), description, *attacker, *defender, battle::engagement::Roll::HIGH);
	ASSERT_LT(high.dealt, defender->getAvailableHealth());
	EXPECT_EQ(high.blows.size(), 2u) << "Defiant kept the retaliation";
	remove(attacker, defender);
}

TEST_F(EngagementCasesTest, SerendipityFavoursOnlyTheFirstStrike)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	while(battle()->getRound() < 2)
		battle()->nextRound();
	const auto serendipity = [this](CStack * attacker, CStack *)
	{
		attacker->removeBonusesRecursive(Selector::type()(BonusType::NO_LUCK));
		battle()->getSide(BattleSide::ATTACKER).luckSerendipity = {true, battle()->getRound(), false, false, false};
	};
	verifyRows(Striker::DOUBLE, Target::PLAIN, serendipity, {{10, 30}, {20, 20}});
	auto [attacker, defender] = deploy(Striker::DOUBLE, Target::PLAIN, 10, 30);
	serendipity(attacker, defender);
	const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	std::vector<bool> lucky;
	for(const auto & made : engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::HIGH).blows)
		if(made.blow.role == engagement::BlowRole::PRIMARY)
			lucky.push_back(made.lucky);
	EXPECT_EQ(lucky, (std::vector{true, false}));
	remove(attacker, defender);
}

TEST_F(EngagementCasesTest, ABadLuckTopNamesNoChance)
{
	startGame();
	startBattle();
	beginCombat();
	// The attacker's bad Luck kills fewer Swordsmen and the answer grows: that needs none of
	// the answering side's own chances.
	fortune = Fortune::UNLUCKY;
	auto [attacker, defender] = deploy(Striker::SINGLE, Target::PLAIN, 20, 20);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	const auto shown = battle::engagement::forecast(*battle(), description, *attacker, *defender);
	EXPECT_GT(shown.taken.damage.max, shown.taken.damage.min);
	EXPECT_EQ(shown.takenTop, battle::engagement::Chance::NONE);
	remove(attacker, defender);
	fortune = Fortune::NONE;
}

TEST_F(EngagementCasesTest, LastStandOnTheShooterKeepsTheRangedAnswer)
{
	namespace engagement = battle::engagement;
	startGame();
	ASSERT_NO_FATAL_FAILURE(learnArmorer(attackerSideHero, newHorizonsArmorer::LAST_STAND_PERK_ID));
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 20; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		battle()->getSide(BattleSide::ATTACKER).armorerLastStandUsed = false;
		ASSERT_NO_FATAL_FAILURE(checkVolley(Shooter::DOUBLE, Mark::SHOOTS_BACK, 1, 30, seedValue));
	}
	battle()->getSide(BattleSide::ATTACKER).armorerLastStandUsed = false;
	auto [shooter, target] = deployVolley(Shooter::DOUBLE, Mark::SHOOTS_BACK, 1, 30);
	const auto description = engagement::rangedEngagement(*battle(), *shooter, *target);
	ASSERT_TRUE(description.supported()) << description.unsupported;
	std::vector<engagement::BlowRole> roles;
	for(const auto & made : engagement::walk(*battle(), description, *shooter, *target, engagement::Roll::LOW).blows)
		roles.push_back(made.blow.role);
	using enum engagement::BlowRole;
	EXPECT_EQ(roles, (std::vector{PRIMARY, COUNTERFIRE, RANGED_RETALIATION})) << "no second shot, the answer still comes";
	remove(shooter, target);
}

TEST_F(EngagementCasesTest, AttacksBeyondTheSpannedChancesOrUnfollowableSpellsAreRefused)
{
	startGame();
	startBattle();
	beginCombat();
	// Two blows with three or more chances each: more than five rolls.
	auto [attacker, defender] = deploy(Striker::DOUBLE, Target::PLAIN, 10, 30);
	for(const auto spell : {SpellID::SLOW, SpellID::WEAKNESS, SpellID::BLIND, SpellID::CURSE, SpellID::DISRUPTING_RAY})
		grant(attacker, BonusType::SPELL_AFTER_ATTACK, 50, BonusSubtypeID(SpellID(spell)));
	ASSERT_GE(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}).blows.size(), 2u);
	const auto many = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	EXPECT_EQ(many.unsupported, battle::engagement::afterHit::TOO_MANY);
	remove(attacker, defender);
	// Dispel Helpful against a buffed target is not followed.
	auto * fly = addStack(BattleSide::ATTACKER, creatureByName("core:fireDragonFly"), BattleHex(5, 5), 10);
	auto * buffed = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	calm(fly, buffed);
	auto stoneSkin = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 5,
		BonusSourceID(SpellID(SpellID::STONE_SKIN)), BonusSubtypeID(PrimarySkill::DEFENSE));
	stoneSkin->turnsRemain = 3;
	buffed->addNewBonus(stoneSkin);
	const auto dispel = battle::engagement::meleeEngagement(*battle(), *fly, *buffed, {fly->getPosition()});
	EXPECT_EQ(dispel.unsupported, "spell after attack: core:dispelHelpful");
	remove(fly, buffed);
}

TEST_F(EngagementCasesTest, ADescriptionScopeReadsAChangedUnitAgain)
{
	startGame();
	startBattle();
	beginCombat();
	const battle::engagement::DescriptionScope scope;
	auto [attacker, defender] = deploy(Striker::SINGLE, Target::PLAIN, 10, 10);
	const auto describe = [&]
	{
		return battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	};
	EXPECT_TRUE(describe().afterHit[0].empty());
	grant(attacker, BonusType::SPELL_AFTER_ATTACK, 50, BonusSubtypeID(SpellID(SpellID::BLIND)));
	EXPECT_EQ(describe().afterHit[0].size(), 1u) << "the attacker gained a chance since the first description";
	remove(attacker, defender);
}
