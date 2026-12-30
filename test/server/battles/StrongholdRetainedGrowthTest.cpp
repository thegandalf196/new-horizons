/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsAttackControllers.h"
#include "../../../lib/battle/NewHorizonsChargeSpecialties.h"
#include "../../../lib/battle/NewHorizonsMachineSpecialties.h"
#include "../../../lib/battle/NewHorizonsSpecialtyEvents.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../../lib/nativeRules/CapturedRuleRef.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/CSpell.h"

namespace strongholdRetainedGrowthTest
{

namespace
{
enum class Capture { Current, Historical, Mixed };
class StrongholdRetainedGrowthTest : public CastleSpecialtyTest,
	public ::testing::WithParamInterface<Capture>
{
protected:
	void mapLoaded(CMap * map) override
	{
		CastleSpecialtyTest::mapLoaded(map);
		JsonNode document(JsonPath::builtin("config/newHorizonsHeroes"));
		for(const auto & key : stripped)
			document["revisedSpecialties"].Struct().erase(key);
		if(GetParam() != Capture::Current)
			document["revisedSpecialties"].Struct().erase("strongholdLevelScaling");
		if(GetParam() == Capture::Mixed)
		{
			document["revisedSpecialties"]["strongholdLevelScaling"]["core:gretchin"].Bool() = true;
			document["revisedSpecialties"]["strongholdLevelScaling"]["core:vey"].Bool() = true;
		}
		// Restore the alternate captured document before hero initialization. The
		// generic all-faction levelScaling row deliberately survives in all cases.
		using CapturedDevelopment = nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldDevelopment>;
		CapturedDevelopment captured(document), restored;
		CMemorySerializer saved;
		saved.oser & captured;
		saved.iser & restored;
		EXPECT_EQ(restored.document(), document);
		auto rules = restored.document();
		rules.setOverrideFlag(true);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
	}

	bool grows(std::string_view hero) const
	{
		if(hero == "core:yog") return false;
		return GetParam() == Capture::Current || (GetParam() == Capture::Mixed
			&& (hero == "core:gretchin" || hero == "core:vey"));
	}

	void prepare(const char * hero, const char * creature, int level = 10)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, level, false));
		attackerSideHero->initHero(*gameHandler->randomizer);
		ASSERT_EQ(attackerSideHero->level, level);
		EXPECT_EQ(newHorizonsHeroes::strongholdLevelScalingEnabled(*attackerSideHero, hero), grows(hero));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		actor = place(BattleSide::ATTACKER, creature, BattleHex(7, 5), 20, 1000);
		enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 10000, 100);
		ASSERT_TRUE(actor && enemy);
	}

	int attachedValue(const std::string & operation) const
	{
		const std::string suffix = ':' + operation;
		int result = 0;
		for(const auto & bonus : attackerSideHero->getExportedBonusList())
			if(bonus->stacking.starts_with("new-horizons:ordinary-passive:core:jabarkas:")
				&& bonus->stacking.ends_with(suffix))
				result += bonus->val;
		return result;
	}
};
}

TEST_P(StrongholdRetainedGrowthTest, HeavyBatteryScalesOnlyTheExistingSiegeTerm)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:gurnisson", "core:ballista"));
	const auto & rules = attackerSideHero->getCapabilityRules();
	for(const std::string output : {"ballistaDamage", "catapultStructuralDamage"})
	{
		const auto & formula = rules["siege"]["outputs"][output];
		const int64_t term = formula["siegeCoefficientHalf"].Integer() * 100 / 2;
		const int bonus = grows("core:gurnisson") ? 31 : 25;
		EXPECT_EQ(newHorizonsMachineSpecialties::siegeOutput(*attackerSideHero, rules, 100, output),
			formula["base"].Integer() + term + term * bonus / 100);
	}
}

TEST_P(StrongholdRetainedGrowthTest, GoblinFirstStrikeUsesItsOwnCaptureAndIsSpentByAnAcceptedAttack)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:gretchin", "core:hobgoblin"));
	effect(actor, Bonus(BonusDuration::ONE_BATTLE, BonusType::BLOCKS_RETALIATION,
		BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(actor));
	BattleAttackInfo attack(actor, enemy, 0, false);
	EXPECT_EQ(newHorizonsSpecialtyEvents::firstStrikeFinalMultiplier(*battle(), attack),
		grows("core:gretchin") ? 163 : 150);
	attack.retaliation = true;
	EXPECT_EQ(newHorizonsSpecialtyEvents::firstStrikeFinalMultiplier(*battle(), attack),
		grows("core:gretchin") ? 163 : 150);
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(actor, enemy, actor->getPosition())));
	EXPECT_TRUE(actor->hasBonus(CSelector(newHorizonsSpecialtyEvents::isGoblinFrenzySpent)));
	attack.retaliation = false;
	EXPECT_EQ(newHorizonsSpecialtyEvents::firstStrikeFinalMultiplier(*battle(), attack), 100);
}

TEST_P(StrongholdRetainedGrowthTest, RidersExploitKeepsOrdinaryRetaliationEligibility)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:tyraxor", "core:hobgoblinWolfRider"));
	BattleAttackInfo attack(actor, enemy, 0, false);
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack), 100);
	const auto ordinary = battle()->battleEstimateDamage(attack);
	enemy->counterAttacks.use(10);
	ASSERT_FALSE(enemy->counterAttacks.canUse());
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack),
		grows("core:tyraxor") ? 125 : 120);
	const auto enhanced = battle()->battleEstimateDamage(attack);
	EXPECT_GT(enhanced.damage.min, ordinary.damage.min);
	attack.secondaryAttack = true;
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureDamageMultiplier(*battle(), attack), 100);
}

TEST_P(StrongholdRetainedGrowthTest, StormWingsRequiresVoluntaryFlightAndKeepsItsCap)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:shiva", "core:roc"));
	BattleAttackInfo attack(actor, enemy, 4, false);
	attack.voluntaryFlightDistance = 4;
	EXPECT_EQ(newHorizonsChargeSpecialties::stormWingsDefenseIgnorePercent(*battle(), attack),
		grows("core:shiva") ? 34 : 25);
	attack.voluntaryFlightDistance = 3;
	EXPECT_EQ(newHorizonsChargeSpecialties::stormWingsDefenseIgnorePercent(*battle(), attack), 0);
	attack.voluntaryFlightDistance = 4;
	attackerSideHero->level = 100;
	EXPECT_EQ(newHorizonsChargeSpecialties::stormWingsDefenseIgnorePercent(*battle(), attack),
		grows("core:shiva") ? 50 : 25);
}

TEST_P(StrongholdRetainedGrowthTest, KrellionMasteryBelongsOnlyToHisExplicitCapture)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:krellion", "core:ogre", 9));
	EXPECT_EQ(newHorizonsAttackControllers::bloodlustLevel(*battle(), *actor), 2);
	attackerSideHero->level = 10;
	EXPECT_EQ(newHorizonsAttackControllers::bloodlustLevel(*battle(), *actor), grows("core:krellion") ? 3 : 2);
	EXPECT_EQ(newHorizonsAttackControllers::bloodlustLevel(*battle(), *enemy), 2);
}

TEST_P(StrongholdRetainedGrowthTest, FuryFlatBonusesRefreshAtLevelUpWithoutScalingOrcRage)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:jabarkas", "core:orc", 1));
	EXPECT_EQ(attachedValue("attack"), 2);
	EXPECT_EQ(attachedValue("defense"), 2);
	EXPECT_EQ(attachedValue("damage"), 1);
	while(attackerSideHero->level < 35)
		attackerSideHero->levelUp();
	ASSERT_EQ(attackerSideHero->level, 35);
	EXPECT_EQ(attachedValue("attack"), grows("core:jabarkas") ? 4 : 2);
	EXPECT_EQ(attachedValue("defense"), grows("core:jabarkas") ? 4 : 2);
	EXPECT_EQ(attachedValue("damage"), grows("core:jabarkas") ? 2 : 1);
	EXPECT_EQ(attachedValue("ownCasualties"), 100) << "Orc Rage's deficit factor remains unchanged";
	attackerSideHero->levelUp();
	ASSERT_EQ(attackerSideHero->level, 36);
	EXPECT_EQ(attachedValue("attack"), grows("core:jabarkas") ? 4 : 2);
	EXPECT_EQ(attachedValue("defense"), grows("core:jabarkas") ? 4 : 2);
	EXPECT_EQ(attachedValue("damage"), grows("core:jabarkas") ? 2 : 1) << "refresh must replace, not stack";
}

TEST_P(StrongholdRetainedGrowthTest, ArchshamanGrowthSharesAllThreeCreatureSpellsAndRefreshesOnce)
{
	ASSERT_NO_FATAL_FAILURE(prepare("core:vey", "core:ogreMage", 10));
	EXPECT_EQ(actor->casts.total(), grows("core:vey") ? 4 : 3);
	while(attackerSideHero->level < 20)
		attackerSideHero->levelUp();
	ASSERT_EQ(attackerSideHero->level, 20);
	const int total = grows("core:vey") ? 5 : 3;
	EXPECT_EQ(actor->casts.total(), total);
	attackerSideHero->levelUp();
	ASSERT_EQ(attackerSideHero->level, 21);
	EXPECT_EQ(actor->casts.total(), total) << "refresh must replace, not stack";
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	const auto mana = attackerSideHero->getManaAvailable();
	int spent = 0;
	for(const auto spell : {SpellID(SpellID::MISFORTUNE), SpellID(SpellID::BLOODLUST), SpellID(SpellID::BERSERK)})
	{
		EXPECT_EQ(actor->getSpellSchoolLevel(spell.toSpell(), nullptr), 2);
		ASSERT_NO_FATAL_FAILURE(activate(actor));
		auto action = spellAt(BattleSide::ATTACKER, spell, spell == SpellID(SpellID::BLOODLUST) ? actor : enemy);
		action.actionType = EActionType::MONSTER_SPELL;
		action.stackNumber = actor->unitId();
		ASSERT_TRUE(submit(action));
		EXPECT_EQ(actor->casts.available(), total - ++spent);
		EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
		advanceRound();
	}
}

TEST_P(StrongholdRetainedGrowthTest, HistoricalYogStunKeepsItsCoefficientWithoutActivatingStaffbreaker)
{
	stripped = {"staffbreaker"};
	ASSERT_NO_FATAL_FAILURE(prepare("core:yog", "core:cyclop", 30));
	EXPECT_FALSE(newHorizonsHeroes::staffbreakerRules(attackerSideHero));
	EXPECT_EQ(newHorizonsHeroes::ordinaryCreatureSpecialtyValue(*battle(), *actor, "core:yog"), 25);
}

INSTANTIATE_TEST_SUITE_P(CurrentHistoricalMixed, StrongholdRetainedGrowthTest,
	::testing::Values(Capture::Current, Capture::Historical, Capture::Mixed));
}
