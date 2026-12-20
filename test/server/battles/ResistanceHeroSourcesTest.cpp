/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../battle/ResistanceTestRules.h"
#include "../../PerkStateFixture.h"
#include "../../PerkTestSetup.h"

#include "HeroCommandFixture.h"

#include "../../../lib/CSkillHandler.h"
#include "../../../lib/battle/NewHorizonsBattlecraft.h"
#include "../../../lib/battle/resistance/ResistanceAttack.h"
#include "../../../lib/battle/resistance/ResistanceSources.h"
#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"

// The attack facts of the Resistance rules, prepared by the battle itself from
// real heroes: Orders, Skills and perks are given the ordinary way and the
// Resistance an attack meets is read off the battle's own damage estimate.

class ResistanceHeroSourcesTest : public HeroCommandFixture
{
protected:
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(rules);
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	static SecondarySkill skill(const char * id)
	{
		return SecondarySkill(SecondarySkill::decode(id));
	}

	/// A hero with no Skill, no specialty bonus and no primary rating.
	static void strip(CGHeroInstance * hero)
	{
		for(const auto & bonus : hero->getHeroType()->specialty)
			hero->removeBonus(bonus);
		for(int i = 0; i < LIBRARY->skillh->size(); ++i)
			hero->setSecSkillLevel(SecondarySkill(i), MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
		for(auto primary : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE, PrimarySkill::SPELL_POWER, PrimarySkill::KNOWLEDGE})
			hero->setPrimarySkill(primary, 0, ChangeValueMode::ABSOLUTE);
	}

	void accept(CGHeroInstance * hero, const char * skillId, const char * perkId)
	{
		const auto rank = [hero](const std::string & id) { return hero->getPerkSkillRank(id); };
		for(uint64_t offerSeed = 0; offerSeed < perkTestSetup::seedLimit(hero->getPerkState(), 4096); ++offerSeed)
		{
			const auto offers = perkTestSetup::forSkill(hero->getPerkState(), skillId, rank, offerSeed, hero->getPerkOfferWeightContext());
			for(size_t choice = 0; choice < offers.size(); ++choice)
			{
				if(offers[choice].selection.skillId != skillId || offers[choice].selection.perkId != perkId)
					continue;
				gameHandler->levelUpHero(hero, offers, choice, offerSeed, false);
				ASSERT_TRUE(hero->hasActivePerk(skillId, perkId));
				return;
			}
		}
		FAIL() << "The perk was not legally offered: " << perkId;
	}

	int32_t met(const CStack * attacker, const CStack * defender, bool shooting = false) const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(attacker, defender, 0, shooting)).resistanceUsedBasisPoints;
	}
};

TEST_F(ResistanceHeroSourcesTest, HoldTheLineAndArmorerOfARealHeroAreSourcesUnderTheirCeilings)
{
	startGame();
	strip(attackerSideHero);
	strip(defenderSideHero);
	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 10, ChangeValueMode::ABSOLUTE);
	startBattle();
	beginCombat();
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(leftHex), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
	ASSERT_EQ(met(enemy, held), 0);
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	// 10 + 0.20 x Defense 10 = 12, the first Order of the list and its only cause.
	EXPECT_EQ(met(enemy, held), 1200);
	// The enemy's own stacks are under no Order.
	EXPECT_EQ(met(held, enemy), 0);
	attackerSideHero->setSecSkillLevel(skill("new-horizons:armorer"), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(met(enemy, held), 1200 + 1500);
	// Battlecraft on a Defending stack: the Expert rank, 15.
	attackerSideHero->setSecSkillLevel(skill("new-horizons:battlecraft"), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(met(enemy, held), 1200 + 1500);
	held->defending = true;
	ASSERT_EQ(newHorizonsBattlecraft::defendReductionPercent(attackerSideHero), 15);
	EXPECT_EQ(met(enemy, held), 1200 + 1500 + 1500);
}

class ResistanceHoldTheLineCeilingTest : public ResistanceHeroSourcesTest, public testing::WithParamInterface<bool>
{
};

TEST_P(ResistanceHoldTheLineCeilingTest, ShieldMasterLiftsTheCeilingOfHoldTheLine)
{
	const bool master = GetParam();
	startGame();
	strip(attackerSideHero);
	strip(defenderSideHero);
	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 60, ChangeValueMode::ABSOLUTE);
	if(master)
	{
		attackerSideHero->setSecSkillLevel(skill("new-horizons:armorer"), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(accept(attackerSideHero, "new-horizons:armorer", "new-horizons:armorer.shieldMaster"));
	}
	startBattle();
	beginCombat();
	auto * held = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(leftHex), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
	const auto before = met(enemy, held);
	ASSERT_EQ(before, master ? 500 : 0); // Armorer, Basic rank
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	// 10 + 12 = 22 (27 with Shield Master) on the older payload: 15, or 20 with the perk.
	EXPECT_EQ(met(enemy, held) - before, master ? 2000 : 1500);
}

INSTANTIATE_TEST_SUITE_P(WithAndWithoutShieldMaster, ResistanceHoldTheLineCeilingTest, testing::Bool());

TEST_F(ResistanceHeroSourcesTest, TazarsHoldoutGivesHoldingStacksFlatResistance)
{
	startGame();
	strip(attackerSideHero);
	strip(defenderSideHero);
	defenderSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:tazar")));
	defenderSideHero->level = 11;
	startBattle();
	auto * enemy = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(leftHex), 100);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
	// Not Holding: Holdout gives nothing.
	EXPECT_EQ(met(enemy, defender), 0);
	defender->defending = true;
	// 5% plus 1% per 4 hero levels: level 11 gives 7%.
	EXPECT_EQ(met(enemy, defender), 700);
	defenderSideHero->level = 30;
	EXPECT_EQ(met(enemy, defender), 1000);
	defenderSideHero->level = 11;
	// Battlefield Mastery: a doubled Defend reads the rank value and gives Defense instead.
	defenderSideHero->setSecSkillLevel(skill("new-horizons:battlecraft"), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	const auto plain = battle()->calculateDmgRange(BattleAttackInfo(enemy, defender, 0, false));
	EXPECT_EQ(plain.resistanceUsedBasisPoints, 700 + 500);
	defender->battlecraftDefendMasteryDoubled = true;
	const auto doubled = battle()->calculateDmgRange(BattleAttackInfo(enemy, defender, 0, false));
	EXPECT_EQ(doubled.resistanceUsedBasisPoints, 700 + 500);
	EXPECT_LT(doubled.damage.min, plain.damage.min);
}
