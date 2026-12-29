/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/entities/hero/HeroAttributeScale.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/Problem.h"
#include "../../../lib/spells/SpellCostDiscount.h"

/// Items that change how strong, how dear or how long the spells of a hero are, and items for one Order.
class ReworkedSpellItemsTest : public ReworkedArtifactFixture
{
protected:
	static constexpr auto LIGHT = "core:bless";
	static constexpr auto DEAR_LIGHT = "new-horizons:holyWrath"; // a quarter of the cheapest spell rounds away
	static constexpr auto SHADOW = "core:curse";
	static constexpr auto CHAOS = "core:berserk";
	static constexpr auto HAVOC = "core:fireball";
	static constexpr auto GREAT = "core:meteorShower";

	static const CSpell * spell(const char * id) { return SpellID(SpellID::decode(id)).toSpell(); }

	int power(const char * id, const CGHeroInstance * hero) const { return hero->getEffectPower(spell(id)); }

	int gainedPower(const char * id) const
	{
		return power(id, attackerSideHero) / heroAttributes::RATING_PER_POINT
			- attackerSideHero->getPrimSkillLevel(PrimarySkill::SPELL_POWER);
	}

	int cost(const char * id, const CGHeroInstance * hero) const { return battle()->battleGetSpellCost(spell(id), hero); }

	void takeOff(ArtifactPosition slot) { gameHandler->removeArtifact(ArtifactLocation(attackerSideHero->id, slot)); }

	void wasCast(const char * id)
	{
		battle()->getSide(BattleSide::ATTACKER).wisdomCombatState.recordCompletedCast(spell(id)->getId(), std::max<int>(0, battle()->getRound()));
	}

	int rounds(const char * id, const CStack * target) const
	{
		spells::BattleCast parameters(battle(), attackerSideHero, spells::Mode::HERO, spell(id));
		return parameters.mechanicsForTarget({spells::Destination(target)})->getEffectDuration();
	}
};

TEST_F(ReworkedSpellItemsTest, HelmetsRaiseTheSpellPowerOfOneSchool)
{
	struct Helmet { const char * artifact; const char * school; int points; };
	const std::vector<Helmet> helmets{{"core:helmOfTheAlabasterUnicorn", LIGHT, 1}, {"core:skullHelmet", SHADOW, 1},
		{"core:helmOfChaos", CHAOS, 2}, {"core:hellstormHelmet", HAVOC, 3}, {"core:helmOfHeavenlyEnlightenment", LIGHT, 3}};
	ASSERT_NO_FATAL_FAILURE(startBattleWearing(helmets.front().artifact, ArtifactPosition::HEAD));
	for(const auto & helmet : helmets)
	{
		takeOff(ArtifactPosition::HEAD);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(helmet.artifact)), ArtifactPosition::HEAD);
		for(const auto * id : {LIGHT, SHADOW, CHAOS, HAVOC})
			EXPECT_EQ(gainedPower(id), id == helmet.school ? helmet.points : 0) << helmet.artifact << " " << id;
	}
}

TEST_F(ReworkedSpellItemsTest, NecklaceMakesLightSpellsCheaper)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:celestialNecklaceOfBliss", ArtifactPosition::NECK));
	const int light = cost(DEAR_LIGHT, attackerSideHero);
	const int shadow = cost(SHADOW, attackerSideHero);
	EXPECT_EQ(attackerSideHero->getSpellCost(spell(DEAR_LIGHT)), light);
	const auto breakdown = battle()->battleGetSpellCostBreakdown(spell(DEAR_LIGHT), attackerSideHero);
	ASSERT_FALSE(breakdown.stages.empty());
	EXPECT_EQ(breakdown.stages.back().kind, SpellCostStage::Kind::ITEMS);
	takeOff(ArtifactPosition::NECK);
	EXPECT_EQ(light, spellCostDiscount::apply(cost(DEAR_LIGHT, attackerSideHero), 75));
	EXPECT_EQ(shadow, cost(SHADOW, attackerSideHero));
}

TEST_F(ReworkedSpellItemsTest, SpeculumMakesOnlySmallEnemySpellsDearer)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:speculum", ArtifactPosition::MISC1));
	ASSERT_EQ(battle()->battleGetSpellLevel(spell(LIGHT)->getId()), 1);
	ASSERT_GT(battle()->battleGetSpellLevel(spell(GREAT)->getId()), 1);
	const int small = cost(LIGHT, defenderSideHero);
	const int large = cost(GREAT, defenderSideHero);
	const int own = cost(LIGHT, attackerSideHero);
	takeOff(ArtifactPosition::MISC1);
	EXPECT_EQ(small, cost(LIGHT, defenderSideHero) + 1);
	EXPECT_EQ(large, cost(GREAT, defenderSideHero));
	EXPECT_EQ(own, cost(LIGHT, attackerSideHero));
}

TEST_F(ReworkedSpellItemsTest, OrbOfInhibitionWeighsOnBothHeroes)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:orbOfInhibition", ArtifactPosition::MISC1));
	const auto measure = [this] { return std::array{cost(HAVOC, attackerSideHero), cost(HAVOC, defenderSideHero),
		power(HAVOC, attackerSideHero), power(HAVOC, defenderSideHero)}; };
	const auto worn = measure();
	EXPECT_EQ(battle()->battleCanCastSpell(defenderSideHero, spells::Mode::CREATURE_ACTIVE), ESpellCastProblem::OK);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:orbOfInhibition")), ArtifactPosition::MISC2);
	EXPECT_EQ(measure(), worn) << "a second Orb adds nothing";
	takeOff(ArtifactPosition::MISC2);
	takeOff(ArtifactPosition::MISC1);
	const auto plain = measure();
	for(const int hero : {0, 1})
	{
		EXPECT_EQ(worn[hero], 2 * plain[hero]);
		EXPECT_EQ(worn[2 + hero], plain[2 + hero] * 75 / 100);
	}
}

TEST_F(ReworkedSpellItemsTest, TotalRecallPaysForTheFirstRepeatedSpell)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:pendantOfTotalRecall", ArtifactPosition::NECK));
	EXPECT_GT(cost(LIGHT, attackerSideHero), 0);
	wasCast(LIGHT);
	EXPECT_EQ(cost(LIGHT, attackerSideHero), 0);
	EXPECT_GT(cost(HAVOC, attackerSideHero), 0);
	wasCast(HAVOC);
	EXPECT_EQ(cost(HAVOC, attackerSideHero), 0);
	wasCast(HAVOC);
	EXPECT_GT(cost(HAVOC, attackerSideHero), 0);
	EXPECT_GT(cost(LIGHT, attackerSideHero), 0) << "one free spell in a battle";
}

TEST_F(ReworkedSpellItemsTest, CapeProlongsOnlyTheFirstSpell)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:capeOfConjuring", ArtifactPosition::SHOULDERS));
	const auto * ours = own("core:swordsman");
	const int first = rounds(LIGHT, ours);
	wasCast(HAVOC);
	EXPECT_EQ(rounds(LIGHT, ours), first) << "a spell without a duration does not use it up";
	wasCast(SHADOW);
	EXPECT_EQ(rounds(LIGHT, ours), first - 2);
}

TEST_F(ReworkedSpellItemsTest, RecantersCloakAllowsGreatSpellsOnce)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:recantersCloak", ArtifactPosition::SHOULDERS));
	const auto refused = [this](const char * id)
	{
		spells::BattleCast parameters(battle(), attackerSideHero, spells::Mode::HERO, spell(id));
		spells::detail::ProblemImpl problem;
		spell(id)->battleMechanics(&parameters)->canBeCast(problem);
		std::vector<std::string> texts;
		problem.getAll(texts);
		return std::ranges::any_of(texts, [](const auto & text) { return boost::contains(text, "only once"); });
	};
	EXPECT_EQ(battle()->battleMaxSpellLevel(BattleSide::ATTACKER), GameConstants::SPELL_LEVELS);
	ASSERT_GE(battle()->battleGetSpellLevel(spell(GREAT)->getId()), 3);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::SPELLBOOK), ArtifactPosition::SPELLBOOK);
	attackerSideHero->addSpellToSpellbook(spell(GREAT)->getId());
	attackerSideHero->addSpellToSpellbook(spell(LIGHT)->getId());
	for(const auto * skill : {"new-horizons:havocMagic", "new-horizons:lightMagic"})
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setNormalSpellPoints(500);
	own("core:swordsman");
	enemy("core:swordsman");
	beginCombat();
	EXPECT_FALSE(refused(GREAT));
	wasCast(GREAT);
	wasCast(LIGHT);
	EXPECT_TRUE(refused(GREAT));
	EXPECT_FALSE(refused(LIGHT));
}

TEST_F(ReworkedSpellItemsTest, SwordOfJudgementHurtsUndeadAndInferno)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:swordOfJudgement", ArtifactPosition::RIGHT_HAND));
	const auto * ours = own("core:swordsman");
	const auto * theirs = enemy("core:swordsman");
	const auto against = [&](const char * creature, int place)
	{
		// Damage bonuses add up, so the share is measured where the blow has no Attack advantage.
		return percentMore(damage(ours, enemy(creature, place)), damage(theirs, own(creature, place)));
	};
	EXPECT_NEAR(against("core:boneDragon", 1), 20, 0.5);
	EXPECT_NEAR(against("core:devil", 2), 20, 0.5);
	EXPECT_NEAR(against("core:archangel", 3), 0, 0.5);
	EXPECT_EQ(gainedPower(LIGHT), 2);
	EXPECT_EQ(gainedPower(HAVOC), 0);
}

TEST_F(ReworkedSpellItemsTest, GladiusServesPressTheAttack)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:titansGladius", ArtifactPosition::RIGHT_HAND));
	EXPECT_EQ(gainedAttack(), 15);
	EXPECT_EQ(gainedDefense(), -10);
	EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::ORDER_DAMAGE, BonusSubtypeID(BonusCustomSubtype::orderPressTheAttack)), 10);
}

TEST_F(ReworkedSpellItemsTest, ItemPointsAddToTheDamageOfAnOrder)
{
	ASSERT_NO_FATAL_FAILURE(prepareCommands());
	const auto * ours = own("core:pikeman");
	const auto * angels = enemy("core:archangel");
	for(const auto & [order, subtype] : {std::pair{HeroCommand::PRESS_THE_ATTACK, BonusCustomSubtype::orderPressTheAttack},
		std::pair{HeroCommand::STAND_READY, BonusCustomSubtype::orderStandReady}})
	{
		const auto blow = [&](bool active)
		{
			BattleAttackInfo info(ours, angels, 0, false);
			info.bracePreemptive = active && order == HeroCommand::STAND_READY;
			return battle()->calculateDmgRange(info).damage.max;
		};
		const auto plain = blow(false);
		ASSERT_TRUE(issue(order, order == HeroCommand::STAND_READY ? ours : nullptr));
		const auto ordered = blow(true);
		EXPECT_NE(ordered, plain);
		const auto points = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::ORDER_DAMAGE,
			BonusSource::OTHER, 10, BonusSourceID(), BonusSubtypeID(subtype));
		attackerSideHero->addNewBonus(points);
		EXPECT_NEAR(100.0 * static_cast<double>(blow(true) - ordered) / static_cast<double>(plain), 10, 0.7);
		attackerSideHero->removeBonus(points);
		advanceRound();
	}
}
