/*
 * ArcaneOverflowProjectionTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "../OverkillRandomPrayerRules.h"
#include "HeroQueueSelectorFixture.h"
#include "../../AI/BattleAI/ArcaneOverflowValue.h"
#include "../../AI/BattleAI/HeroActionAdmission.h"
#include "../../AI/BattleAI/SearchBudget.h"
#include "../../AI/BattleAI/BattleSearchPolicy.h"
#include "../../AI/BattleAI/HeroActionSelection.h"
#include <map>
#include <set>
#include <cmath>
#include "../../lib/spells/BattleSpellMechanics.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMetamagicOverflow.h"
#include "../../lib/combatScripts/nativeEvents/NativeEventCommon.h"

namespace heroQueueTest
{
class ArcaneOverflowProjectionTest : public HeroQueueSelectorTest
{
protected:
	int policyVersion = 5;
	CStack * collateral = nullptr;
	const SpellID spell{SpellID::MAGIC_ARROW};
	void mapLoaded(CMap * map) override
	{
		HeroQueueSelectorTest::mapLoaded(map);
		auto perks = overkillRandomPrayerRules(); // captured policy 6 roster
		perks["metamagicPolicy"]["version"].Integer() = policyVersion;
		perks["metamagicPolicy"].Struct().erase("friendlyDamageReductionPercentByRank");
		perks["metamagicPolicy"].Struct().erase("debuffRetryChancePercentByRank");
		if(policyVersion == 5)
			perks["metamagicPolicy"]["arcaneOverflowPercentByRank"].Vector()
				= {JsonNode(0), JsonNode(25), JsonNode(50), JsonNode(75)};
		else perks["metamagicPolicy"].Struct().erase("arcaneOverflowPercentByRank");
		// This is a complete captured profile; missing historical fields must stay absent.
		perks.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, overkillRandomPrayerHeroes());
	}
	void prepare(int rank = 3, bool lethal = true, bool secondEnemy = true)
	{
		useRevisedOrders = true;
		ASSERT_NO_FATAL_FAILURE(world());
		ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, spell, "new-horizons:sorceryMagic"));
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:metamagic")),
			rank, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(arena());
		if(secondEnemy)
			collateral = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(9, 5), 1000);
		if(lethal) ASSERT_NO_FATAL_FAILURE(injure(enemy, 1));
		else attackerSideHero->setPrimarySkill(PrimarySkill::SPELL_POWER, 1, ChangeValueMode::ABSOLUTE);
		environment = std::make_shared<QueueEnvironment>(gameState());
		live = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	}
	std::optional<newHorizonsMetamagic::OverflowPreview> preview()
	{
		spells::BattleCast cast(live.get(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
		const auto native = spell.toSpell()->battleMechanics(&cast);
		return newHorizonsMetamagic::previewOverflow(*native, {spells::Destination(enemy)});
	}
};

TEST_F(ArcaneOverflowProjectionTest, ThreeNativeConditionalOutcomesAreAcceptedOnceAndDoNotTouchLiveWorldOrRng)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto before = gameState()->saveToMemory();
	const auto random = wire(*gameHandler->randomizer);
	const auto ambient = wire(dynamic_cast<CRandomGenerator &>(*getRNG()));
	const auto plan = preview();
	ASSERT_TRUE(plan);
	auto chances = *plan;
	// The weighting adapter sees a valid native receipt; these probabilities
	// deliberately exercise all three existing native conditional paths.
	chances.primaryResistanceBasisPoints = chances.secondaryResistanceBasisPoints = 5000;
	auto work = std::make_shared<battleSearch::SearchBudget>(battleSearch::SearchLimits::full().decision);
	PossibleSpellcast candidate;
	candidate.spell = spell.toSpell(); candidate.dest = {spells::Destination(enemy)};
	int visits = 0;
	const auto value = arcaneOverflowAI::expectedLocalValue(chances, *work,
		[&](arcaneOverflowAI::Outcome outcome) -> std::optional<arcaneOverflowAI::LocalUtility>
		{
			++visits;
			auto branch = std::make_shared<HypotheticBattle>(environment.get(), live, nullptr, work);
			const auto admission = heroActionProjection::admitCandidate(*branch, BattleSide::ATTACKER, candidate);
			if(!admission.admitted || !admission.spellAllowance) return std::nullopt;
			spells::BattleCast cast(branch.get(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
			const auto native = spell.toSpell()->battleMechanics(&cast);
			using Native = newHorizonsMetamagic::OverflowProjectionOutcome;
			native->setMetamagicOverflowProjectionOutcome(outcome == arcaneOverflowAI::Outcome::PrimaryResisted
				? Native::PrimaryResisted : outcome == arcaneOverflowAI::Outcome::PrimaryOnly ? Native::SpillResisted : Native::BothLand);
			native->castEval(branch->getServerCallback(), {spells::Destination(branch->battleGetUnitByID(enemy->unitId()))});
			const bool accepted = branch->projectAcceptedHeroSpell(BattleSide::ATTACKER, spell, enemy->unitId(), *admission.spellAllowance);
			EXPECT_TRUE(accepted);
			EXPECT_FALSE(branch->prepareHeroSpellAllowance(BattleSide::ATTACKER, spell));
			const auto * primary = branch->battleGetUnitByID(enemy->unitId());
			const auto * secondary = branch->battleGetUnitByID(collateral->unitId());
			EXPECT_EQ(primary->alive(), outcome == arcaneOverflowAI::Outcome::PrimaryResisted);
			if(outcome == arcaneOverflowAI::Outcome::BothLand)
				EXPECT_EQ(secondary->getAvailableHealth(), collateral->getAvailableHealth() - plan->damageIfLands);
			else EXPECT_EQ(secondary->getAvailableHealth(), collateral->getAvailableHealth());
			for(const auto id : native->getResolvedHeroRecipients()) EXPECT_EQ(id, enemy->unitId());
			return arcaneOverflowAI::LocalUtility{1, 2};
		});
	ASSERT_TRUE(value);
	EXPECT_EQ(visits, 3);
	EXPECT_FLOAT_EQ(value->immediate, 1);
	EXPECT_FLOAT_EQ(value->completion, 2);
	EXPECT_EQ(gameState()->saveToMemory(), before);
	EXPECT_EQ(wire(*gameHandler->randomizer), random);
	EXPECT_EQ(wire(dynamic_cast<CRandomGenerator &>(*getRNG())), ambient);
}
TEST_F(ArcaneOverflowProjectionTest, NonlethalNativeSpellHasNoOverflowExpectation)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3, false));
	EXPECT_FALSE(preview());
}
TEST_F(ArcaneOverflowProjectionTest, LastEnemyHasNoSecondaryExpectation)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3, true, false));
	EXPECT_FALSE(preview());
}
TEST_F(ArcaneOverflowProjectionTest, MissingRankDoesNotActivateOverflow)
{
	ASSERT_NO_FATAL_FAILURE(prepare(0));
	EXPECT_FALSE(preview());
}
TEST_F(ArcaneOverflowProjectionTest, HistoricalPolicyFourDoesNotActivateOverflow)
{
	policyVersion = 4;
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_FALSE(preview());
}
TEST_F(ArcaneOverflowProjectionTest, AuthoredHandOfFateRetainsItsOwnMultiRecipientKernel)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto fate = SpellID(SpellID::decode("new-horizons:handOfFate"));
	ASSERT_TRUE(fate.hasValue());
	ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, fate, "new-horizons:chaosMagic"));
	spells::BattleCast cast(live.get(), attackerSideHero, spells::Mode::HERO, fate.toSpell());
	const auto native = fate.toSpell()->battleMechanics(&cast);
	EXPECT_EQ(newHorizonsMetamagic::overflowSupport(*native, {spells::Destination(enemy)}),
		newHorizonsMetamagic::OverflowSupport::Inapplicable);
}

TEST_F(ArcaneOverflowProjectionTest, ReadyPrimaryRebirthIsUnknownBeforeAnyNativeSeed)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	for(const auto [type, value] : {std::pair{BonusType::REBIRTH, 100}, std::pair{BonusType::CASTS, 1}})
		effect(enemy, Bonus(BonusDuration::ONE_BATTLE, type, BonusSource::OTHER, value, BonusSourceID()));
	ASSERT_TRUE(enemy->acquireState()->canCast());
	spells::BattleCast cast(live.get(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
	const auto native = spell.toSpell()->battleMechanics(&cast);
	const auto before = gameState()->saveToMemory();
	const auto random = wire(*gameHandler->randomizer);
	EXPECT_EQ(newHorizonsMetamagic::overflowSupport(*native, {spells::Destination(enemy)}, true),
		newHorizonsMetamagic::OverflowSupport::Unsupported);
	EXPECT_EQ(gameState()->saveToMemory(), before);
	EXPECT_EQ(wire(*gameHandler->randomizer), random);
}
TEST_F(ArcaneOverflowProjectionTest, UnrepresentedDeathEventDoesNotBecomeAZeroUtilityForecast)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	// Deliberate unknown marker is fixture input; no event is executed.
	enemy->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::COMBAT_EVENT_TRIGGER, BonusSource::OTHER, 1, BonusSourceID()));
	spells::BattleCast cast(live.get(), attackerSideHero, spells::Mode::HERO, spell.toSpell());
	const auto native = spell.toSpell()->battleMechanics(&cast);
	EXPECT_EQ(newHorizonsMetamagic::overflowSupport(*native, {spells::Destination(enemy)}, true),
		newHorizonsMetamagic::OverflowSupport::Unsupported);
}

}
