/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "../../../client/battle/BattleSpellHitPreview.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/ConsecratedArms.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/modding/IdentifierStorage.h"
#include "../../../lib/modding/ModScope.h"

namespace
{
std::shared_ptr<Bonus> fallbackUnfollowedScript()
{
	const auto script = ScriptID(*LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "script", "destruction", false));
	return std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::COMBAT_EVENT_TRIGGER, BonusSource::OTHER,
		20, BonusSourceID(), BonusSubtypeID(script));
}
}

class EngagementFallbackPreviewTest : public engagementTest::EngagementForecastFixture
{
};

TEST_F(EngagementFallbackPreviewTest, MeleeFallbackMultipliesByBlowCountAndCapsAtTargetHealth)
{
	startGame();
	startBattle();
	beginCombat();
	// 10 Crusaders (2 blows) with an unfollowed attack-event reaction: meleeEngagement refuses
	// after the first blow, so estimateMelee falls back and scales the one-blow estimate by 2.
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(5, 5), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	attacker->addNewBonus(fallbackUnfollowedScript());

	const BattleAttackInfo hit(attacker, defender, 0, false);
	const auto oneBlow = battle()->battleEstimateDamage(hit);
	const auto shown = battle::engagement::estimateMelee(*battle(), hit);
	EXPECT_FALSE(shown.notForecast);
	EXPECT_FALSE(shown.refusal.empty());
	EXPECT_EQ(battleSpellHitPreview::notForecastText(shown), "");
	EXPECT_EQ(shown.dealt.damage.min, oneBlow.damage.min * 2);
	EXPECT_EQ(shown.dealt.damage.max, oneBlow.damage.max * 2);
	EXPECT_GT(shown.taken.damage.max, 0);
	remove(attacker, defender);

	// Against a small stack (3 Swordsmen = 90 HP), the 2x fallback caps at 90 HP and 3 kills.
	auto * striker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(5, 5), 10);
	auto * small = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 3);
	ASSERT_TRUE(striker && small);
	calm(striker, small);
	striker->addNewBonus(fallbackUnfollowedScript());
	const auto capped = battle::engagement::estimateMelee(*battle(), BattleAttackInfo(striker, small, 0, false));
	EXPECT_EQ(capped.dealt.damage.max, 90);
	EXPECT_EQ(capped.dealt.kills.max, 3);
	remove(striker, small);
}

TEST_F(EngagementFallbackPreviewTest, VolleyFallbackPricesRangedRetaliationAnswer)
{
	startGame();
	startBattle();
	beginCombat();
	auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(2, 5), 10);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:archer"), BattleHex(10, 5), 20);
	ASSERT_TRUE(shooter && target);
	calm(shooter, target);
	grant(target, BonusType::RANGED_RETALIATION);
	shooter->addNewBonus(fallbackUnfollowedScript());

	const auto shown = battle::engagement::estimateVolley(*battle(), *shooter, *target);
	EXPECT_FALSE(shown.notForecast);
	EXPECT_FALSE(shown.refusal.empty());
	BattleAttackInfo expectedAnswer(target, shooter, 0, true);
	expectedAnswer.retaliation = true;
	const auto expectedTaken = battle()->battleEstimateDamage(expectedAnswer);
	EXPECT_GT(expectedTaken.damage.max, 0);
	EXPECT_EQ(shown.taken.damage.min, expectedTaken.damage.min);
	EXPECT_EQ(shown.taken.damage.max, expectedTaken.damage.max);
	remove(shooter, target);
}

TEST_F(EngagementFallbackPreviewTest, PreFirstBlowRefusalsMarkNotForecast)
{
	startGame();
	startBattle();
	beginCombat();
	// Spell before attack acts before the first blow lands.
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 10);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	grant(attacker, BonusType::SPELL_BEFORE_ATTACK, 100, BonusSubtypeID(SpellID(SpellID::DISPEL)));
	const auto shown = battle::engagement::estimateMelee(*battle(), BattleAttackInfo(attacker, defender, 0, false));
	EXPECT_TRUE(shown.notForecast);
	EXPECT_EQ(shown.refusal, "spell before attack");
	EXPECT_EQ(battleSpellHitPreview::notForecastText(shown), "not forecast (spell before attack)");
	remove(attacker, defender);
}

TEST_F(EngagementFallbackPreviewTest, RetaliationPreviewUsesFrozenFearlessFirstStrikeAndNoQuarter)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
		{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
	startBattle();
	beginCombat();

	// 1. Frozen defender cannot retaliate.
	{
		auto * a = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
		auto * d = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 10);
		ASSERT_TRUE(a && d);
		calm(a, d);
		d->addNewBonus(std::make_shared<Bonus>(newHorizonsFrozen::makeFrozenMarker(BonusSourceID(), battle()->getRound())));
		DamageEstimation ret;
		battle()->battleEstimateDamage(BattleAttackInfo(a, d, 0, false), &ret);
		EXPECT_EQ(ret.damage.max, 0);
		remove(a, d);
	}

	// 2. Partial Fearless Advance makes retaliation optional (min == 0, max > 0).
	{
		auto * a = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
		auto * d = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		ASSERT_TRUE(a && d);
		calm(a, d);
		consecratedArms::Policy policy;
		policy.rank = 1;
		policy.perks = static_cast<uint16_t>(consecratedArms::Perk::FEARLESS_ADVANCE);
		for(const auto & bonus : consecratedArms::prayerBonuses(consecratedArms::Prayer::DAUNTLESS_ASSAULT, 200, policy, 3, 1))
			a->addNewBonus(std::make_shared<Bonus>(bonus));
		DamageEstimation ret;
		battle()->battleEstimateDamage(BattleAttackInfo(a, d, 0, false), &ret);
		EXPECT_EQ(ret.damage.min, 0);
		EXPECT_GT(ret.damage.max, 0);
		remove(a, d);
	}

	// 3. First Strike retaliates at full current count (before attacker's blow).
	{
		auto * a = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
		auto * d = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 3);
		ASSERT_TRUE(a && d);
		calm(a, d);
		grant(d, BonusType::FIRST_STRIKE, 0, BonusCustomSubtype::damageTypeAll);
		const BattleAttackInfo hit(a, d, 0, false);
		DamageEstimation ret;
		battle()->battleEstimateDamage(hit, &ret);
		const auto fullAnswer = battle()->calculateDmgRange(hit.reverse());
		EXPECT_EQ(ret.damage.min, fullAnswer.damage.min);
		EXPECT_EQ(ret.damage.max, fullAnswer.damage.max);
		remove(a, d);
	}

	// 4. No Quarter: 10 Swordsmen vs 3 Swordsmen (90 HP, 25% = 22.5): LOW leaves 29 HP (answers),
	// HIGH leaves 4 HP (< 22.5, No Quarter strips answer) -> min == 0, max > 0.
	{
		auto * a = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 10);
		auto * d = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 3);
		ASSERT_TRUE(a && d);
		calm(a, d);
		DamageEstimation ret;
		battle()->battleEstimateDamage(BattleAttackInfo(a, d, 0, false), &ret);
		EXPECT_EQ(ret.damage.min, 0);
		EXPECT_GT(ret.damage.max, 0);
		remove(a, d);
	}
}
