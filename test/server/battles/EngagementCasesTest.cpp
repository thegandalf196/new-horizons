/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/NewHorizonsArmorer.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/NewHorizonsDreadCavalry.h"
#include "../../../lib/battle/NewHorizonsParalyzingGaze.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/battle/engagement/EngagementAfterHit.h"
#include "../../../lib/battle/engagement/EngagementCache.h"
#include "../../../lib/bonuses/BonusParameters.h"
#include "../../../lib/spells/CSpell.h"

/// Attacks the description must either follow exactly or report, with the reason, as not described.
class EngagementCasesTest : public engagementTest::EngagementForecastFixture
{
protected:
	/// The attacking side's hero, when a case needs its specialty.
	const char * attackerHero = nullptr;

	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		if(!attackerHero)
			return;
		for(const auto & object : loaded->objects)
			if(auto * hero = dynamic_cast<CGHeroInstance *>(object.get()); hero && hero->getOwner() == PlayerColor(0))
				hero->setHeroType(HeroTypeID(HeroTypeID::decode(attackerHero)));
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

TEST_F(EngagementCasesTest, AKillStrengthensTheNextBlowOfTheStack)
{
	startGame();
	startBattle();
	beginCombat();
	verifyRows(Striker::DOUBLE, Target::PLAIN, [](CStack * attacker, CStack * defender)
	{
		for(auto * stack : {attacker, defender})
		{
			auto gain = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::KILL_DAMAGE, BonusSource::OTHER, 25, BonusSourceID());
			gain->parameters = std::make_shared<BonusParameters>(50);
			stack->addNewBonus(gain);
		}
	});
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
	EXPECT_GE(mostAttackerBlows, 2) << "Ferocity struck again";
	mostAttackerBlows = 0;
	verifyRows(Striker::DOUBLE, Target::PLAIN, ferocious(2), {{1, 30}, {20, 20}});
	EXPECT_GE(mostAttackerBlows, 4) << "Ferocity struck twice more";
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
	// A single blow: what the target has left after it is what No Quarter reads.
	int kept = 0;
	afterAttack = [this, &kept](const CStack *, const CStack * defender)
	{
		const bool answered = std::ranges::any_of(server.attacks, [](const BattleAttack & made) { return made.counter(); });
		kept += answered && defender->alive() && newHorizonsOffense::belowNoQuarterThreshold(defender->getAvailableHealth(),
			battle::getMaximumHealth(*defender)) ? 1 : 0;
	};
	verifyRows(Striker::SINGLE, Target::PLAIN, unspent);
	// A target already badly hurt: the blow leaves it below the threshold, and alive.
	verifyRows(Striker::SINGLE, Target::PLAIN, [this, &unspent](CStack * attacker, CStack * defender)
	{
		unspent(attacker, defender);
		spend(defender, [](battle::CUnitState & state)
		{
			int64_t wound = state.getAvailableHealth() * 2 / 3;
			state.damage(wound);
		});
	}, {{5, 10}});
	afterAttack = {};
	EXPECT_GT(kept, 0) << "a target below the No Quarter threshold still answered";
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
	EXPECT_GT(luckyFirstBlows, 0) << "Serendipity made a first blow lucky";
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

TEST_F(EngagementCasesTest, AttacksBeyondTheSpannedChancesAreRefused)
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

TEST_F(EngagementCasesTest, AStackPetrifiedByThePreemptiveStrikeAnswersNoMore)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:battlecraft",
		{"new-horizons:battlecraft.entrench", "new-horizons:battlecraft.preEmptiveStrike", "new-horizons:battlecraft.battlefieldMastery"}));
	startBattle();
	beginCombat();
	int petrifiedBeforeAnswering = 0;
	int answers = 0;
	afterAttack = [&](const CStack * attacker, const CStack * defender)
	{
		const auto strikes = std::ranges::count_if(server.attacks, [attacker](const BattleAttack & made)
		{
			return made.stackAttacking == attacker->unitId();
		});
		const bool answered = std::ranges::any_of(server.attacks, [](const BattleAttack & made) { return made.counter(); });
		answers += answered ? 1 : 0;
		if(!defender->alive() || !defender->isFrozen())
			return;
		EXPECT_FALSE(answered) << "a petrified stack struck back";
		petrifiedBeforeAnswering += strikes == 2 ? 1 : 0;
	};
	// A stack that Holds and is then given another action, as Second Wind does.
	verifyRows(Striker::SINGLE, Target::PLAIN, [this](CStack * attacker, CStack *)
	{
		spend(attacker, [](battle::CUnitState & state) { state.defending = true; });
		grant(attacker, BonusType::SPELL_AFTER_ATTACK, 50, BonusSubtypeID(SpellID(SpellID::STONE_GAZE)));
	}, {{10, 30}, {20, 20}});
	afterAttack = {};
	EXPECT_GT(petrifiedBeforeAnswering, 0);
	EXPECT_GT(answers, 0);
}

TEST_F(EngagementCasesTest, DefiantAnswersThroughAParalyzingGaze)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsArmorer::SKILL_ID,
		{newHorizonsCombatSkills::PAVISE_PERK_ID, "new-horizons:armorer.defiant", newHorizonsCombatSkills::BASTION_PERK_ID}));
	startBattle();
	beginCombat();
	const auto gazed = [this](CStack *, CStack * defender)
	{
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			battle()->getSide(side).armorerDefiant = {};
		defender->addNewBonus(std::make_shared<Bonus>(newHorizonsParalyzingGaze::marker()));
	};
	// The attacker's forecast reads the enemy hero's Defiant, which its view alone does not see.
	unanswered = 0;
	verifyRows(Striker::SINGLE, Target::PLAIN, gazed, {{10, 30}, {20, 20}});
	verifyRows(Striker::DOUBLE, Target::PLAIN, gazed, {{10, 30}});
	EXPECT_LT(unanswered, 60) << "Defiant kept some answers the token would take";
}

TEST_F(EngagementCasesTest, DefiantThroughAGazeIsJudgedWhereTheAttackerStrikesFrom)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsArmorer::SKILL_ID,
		{newHorizonsCombatSkills::PAVISE_PERK_ID, "new-horizons:armorer.defiant", newHorizonsCombatSkills::BASTION_PERK_ID}));
	startBattle();
	beginCombat();
	// Defiant needs the gazed stack able to strike its attacker back: from the hex the attacker
	// moved to, not from the one it set out from.
	unanswered = 0;
	for(int seedValue = 1; seedValue <= 10; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		ASSERT_NO_FATAL_FAILURE(checkMove("core:royalGriffin", 10, 20, seedValue, [this](CStack *, CStack * defender)
		{
			for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
				battle()->getSide(side).armorerDefiant = {};
			defender->addNewBonus(std::make_shared<Bonus>(newHorizonsParalyzingGaze::marker()));
		}));
	}
	EXPECT_EQ(unanswered, 0) << "Defiant kept every answer the token would take";
}

TEST_F(EngagementCasesTest, AGuardianSpiritShieldIsStruckAsTheServerStrikesIt)
{
	startGame();
	startBattle();
	beginCombat();
	// The walk's hits meet the shields the server's do, with the same damage context.
	verifyRows(Striker::DOUBLE, Target::PLAIN, [this](CStack *, CStack * defender)
	{
		spend(defender, [](battle::CUnitState & state)
		{
			state.guardianSpiritHitPoints = 40;
			state.guardianSpiritRoundsRemaining = 2;
		});
	}, {{10, 30}, {20, 20}});
}

TEST_F(EngagementCasesTest, FiveChancesAreSpannedAndASixthIsRefused)
{
	startGame();
	startBattle();
	beginCombat();
	std::vector<SpellID> chosen;
	const auto chances = [&chosen](CStack * attacker, CStack *)
	{
		for(const auto spell : chosen)
			grant(attacker, BonusType::SPELL_AFTER_ATTACK, 50, BonusSubtypeID(SpellID(spell)));
	};
	// Spells creatures cast after a hit; those a Swordsman can receive count, until six do.
	battle::engagement::Engagement six;
	for(const auto candidate : {SpellID::BLIND, SpellID::CURSE, SpellID::PARALYZE, SpellID::BIND, SpellID::WEAKNESS,
		SpellID::DISEASE, SpellID::SLOW, SpellID::DISRUPTING_RAY})
	{
		chosen.push_back(candidate);
		auto [attacker, defender] = deploy(Striker::SINGLE, Target::PLAIN, 20, 20);
		chances(attacker, defender);
		const auto described = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		remove(attacker, defender);
		if(described.afterHit[0].size() < chosen.size())
			chosen.pop_back();
		else if(chosen.size() == 6)
		{
			six = described;
			break;
		}
	}
	ASSERT_EQ(chosen.size(), 6u);
	EXPECT_EQ(six.unsupported, battle::engagement::afterHit::TOO_MANY);
	chosen.pop_back();
	afterHitLandings = 0;
	verifyRows(Striker::SINGLE, Target::PLAIN, chances, {{20, 20}, {40, 10}});
	EXPECT_GT(afterHitLandings, 0);
}

TEST_F(EngagementCasesTest, RelentlessBarrageBesideCounterfire)
{
	attackerHero = "core:valeska";
	startGame();
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	startBattle();
	beginCombat();
	mostAttackerBlows = 0;
	for(const auto mark : {Mark::SHOOTS_BACK, Mark::PLAIN})
		for(int seedValue = 1; seedValue <= 12; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << "mark " << static_cast<int>(mark) << " seed " << seedValue);
			ASSERT_NO_FATAL_FAILURE(checkVolley(Shooter::SINGLE, mark, 30, 20, seedValue));
		}
	EXPECT_GE(mostAttackerBlows, 2) << "the barrage shot again";
}

TEST_F(EngagementCasesTest, DreadCavalrysFollowUpBlowIsForecast)
{
	attackerHero = "core:tamika";
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 10; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * knights = addStack(BattleSide::ATTACKER, creatureByName("core:blackKnight"), BattleHex(5, 5), 10);
		auto * first = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(6, 5), 1);
		ASSERT_TRUE(knights && first);
		calm(knights, first);
		blockRetaliation(knights);
		ASSERT_TRUE(attack(knights, first->getPosition()));
		if(!newHorizonsDreadCavalry::hasPending(*battle(), knights))
		{
			BattleUnitsChanged pack;
			pack.battleID = BattleID(0);
			pack.changedStacks.emplace_back(knights->unitId(), UnitChanges::EOperation::REMOVE);
			gameHandler->sendAndApply(pack);
			ADD_FAILURE() << "no follow-up blow was granted";
			continue;
		}
		CStack * next = nullptr;
		for(const auto hex : knights->getSurroundingHexes())
			if(!next && hex.isAvailable() && !battle()->battleGetUnitByPos(hex))
				next = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), hex, 10);
		ASSERT_TRUE(next);
		calm(knights, next);
		ASSERT_NO_FATAL_FAILURE(verify(battle::engagement::meleeEngagement(*battle(), *knights, *next, {knights->getPosition()}),
			knights, next, seedValue, [&] { return attack(knights, next->getPosition()); }));
	}
}

TEST_F(EngagementCasesTest, FireShieldTurnsAtTheFirstBlowsKillThresholds)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	// Fire Shield sends back a share of what the first blow deals, and the Sultans the blow
	// leaves answer: a blow one point short of a kill makes the larger answer.
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 64);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:efreetSultan"), BattleHex(6, 5), 6);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	ASSERT_TRUE(description.coupled);
	const auto shown = engagement::forecast(*battle(), description, *attacker, *defender);
	ASSERT_TRUE(shown.spanned) << shown.unspanned;
	// Every value the first blow can strike, at every end of the other blows.
	const std::array ends{engagement::Roll::LOW, engagement::Roll::HIGH, engagement::Roll::BOTH_LOW,
		engagement::Roll::BOTH_HIGH};
	const auto first = engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::LOW, true, 0u);
	ASSERT_FALSE(first.blows.empty());
	const auto range = first.blows.front().range.damage;
	const auto top = engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::LOW, true, 0u,
		nullptr, range.max, true);
	const auto bottom = engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::LOW, true, 0u,
		nullptr, range.min, true);
	ASSERT_GT(top.killed, bottom.killed) << "the first blow's range holds a kill: " << range.min << "-" << range.max
		<< " on " << defender->getAvailableHealth();
	DamageRange dealt{INT64_MAX, 0}, taken{INT64_MAX, 0}, killed{INT64_MAX, 0}, lost{INT64_MAX, 0};
	int64_t endsTaken = 0;
	const auto widen = [](DamageRange & range, int64_t value)
	{
		range = {std::min(range.min, value), std::max(range.max, value)};
	};
	for(auto struck = range.min; struck <= range.max; ++struck)
		for(const auto roll : ends)
		{
			const auto walked = engagement::walk(*battle(), description, *attacker, *defender, roll, true, 0u, nullptr, struck);
			widen(dealt, walked.dealt);
			widen(taken, walked.taken);
			widen(killed, walked.killed);
			widen(lost, walked.lost);
			if(struck == range.min || struck == range.max)
				endsTaken = std::max(endsTaken, walked.taken);
		}
	EXPECT_EQ(shown.dealt.damage.min, dealt.min);
	EXPECT_EQ(shown.dealt.damage.max, dealt.max);
	EXPECT_EQ(shown.dealt.kills.min, killed.min);
	EXPECT_EQ(shown.dealt.kills.max, killed.max);
	EXPECT_EQ(shown.taken.damage.min, taken.min);
	EXPECT_EQ(shown.taken.damage.max, taken.max);
	EXPECT_EQ(shown.taken.kills.min, lost.min);
	EXPECT_EQ(shown.taken.kills.max, lost.max);
	EXPECT_GT(taken.max, endsTaken) << "the ends of the first blow's range miss the largest answer";
	remove(attacker, defender);
}
