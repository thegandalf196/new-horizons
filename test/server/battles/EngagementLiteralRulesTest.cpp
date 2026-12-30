/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementCanonicalTableFixture.h"

#include "../../../client/battle/BattleSpellHitPreview.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/mapping/CMap.h"

/// One rule at a time, worked out by hand from the rules as written: the server's packets at both
/// ends and the forecast must each match the written numbers. The arithmetic of every row is in
/// its comment. Shared rules (see EngagementCanonicalTableTest): a blow deals damage x creatures
/// alive x factor, rounded down once at the end; the factor is 1 + 0.05 per point of Attack above
/// the target's Defense, or 1 - 0.025 per point below; a skill's damage bonus multiplies a factor
/// below 1, as the rules apply it after the Attack/Defense multiplier (above 1 the game adds the
/// two, which the rules leave open; no row here depends on it). Stats as loaded (damage,
/// Attack, Defense, health): Swordsman 5-7 9 11 30, Pikeman 1-3 5 6 10, Archer 2-3 7 4 10 (one
/// shot), Marksman 2-3 7 4 10 (two shots). Every stack is within its hero's Leadership.
class EngagementLiteralRulesTest : public engagementTest::CanonicalTableFixture
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		CanonicalTableFixture::mapLoaded(loaded);
		// The current Orders (Brace!), and Cleave, which ships inactive.
		const JsonNode file(JsonPath::builtin("config/newHorizonsCombat"));
		loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, file["combat"]["heroCommands"]);
		auto perkRules = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
		for(auto & perk : perkRules["skills"][newHorizonsOffense::SKILL]["perks"].Vector())
			if(perk["id"].String() == newHorizonsOffense::CLEAVE)
				perk["effect"]["status"].String() = "active";
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perkRules);
	}

	void begin()
	{
		startBattle();
		beginCombat();
	}

	struct Ends
	{
		int64_t min;
		int64_t max;
	};

	static void expectRange(const DamageRange & range, Ends ends, const char * what)
	{
		EXPECT_EQ(range.min, ends.min) << what;
		EXPECT_EQ(range.max, ends.max) << what;
	}

	/// The forecast the attacking player is shown for `row`, its units placed as for the server.
	battle::engagement::Forecast forecastOf(const Row & row)
	{
		const auto placed = place(row);
		if(!placed.attacker || !placed.defender)
		{
			ADD_FAILURE() << "placing";
			return {};
		}
		const CPlayerBattleCallback view(battle(), PlayerColor(0));
		auto result = shown(view, row, placed.attacker, placed.defender);
		clear(placed);
		return result;
	}

	/// The defender's side Order, issued this round.
	void defenderOrder(HeroCommand command)
	{
		HeroOrderState state;
		state.command = command;
		state.issuedRound = battle()->getRound();
		battle()->setHeroOrderState(BattleSide::DEFENDER, state);
	}

	void heroDefense(CGHeroInstance * hero, int value)
	{
		hero->setPrimarySkill(PrimarySkill::DEFENSE, value, ChangeValueMode::ABSOLUTE);
	}
};

using LiteralRole = battle::engagement::BlowRole;

TEST_F(EngagementLiteralRulesTest, RainOfArrowsTakesThirtyFivePercentOfWhatTheTargetLost)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "archery", {"targetCaller", "highArc", "rainOfArrows"}));
	begin();
	// 4 Archers 6 hexes from 10 Swordsmen (no distance penalty), Expert Archery: 0.90 (7 on 11)
	// x 1.30 = 1.17. Rain of Arrows: 35% of the damage the target actually lost, rounded down,
	// on the enemy beside the target, here 10 Pikemen.
	// Least: 8 x 1.17 = 9, none; 9 x 0.35 = 3.15, 3 on the Pikemen, none.
	// Most: 12 x 1.17 = 14, none; 14 x 0.35 = 4.9, 4, none.
	Row row{"core:archer", "core:swordsman", 4, 10, true, "A>D 9/0; A>B 3/0", "A>D 14/0; A>B 4/0", {LiteralRole::PRIMARY}};
	row.attackerHex = BattleHex(2, 5);
	row.defenderHex = BattleHex(6, 5);
	row.beside = "core:pikeman";
	row.besides = 10;
	row.besideHex = BattleHex(7, 5);
	row.injuries = true;
	check(row);
}

TEST_F(EngagementLiteralRulesTest, NoQuarterTakesTheAnswerBelowAQuarterOfMaximumHealth)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
		{"new-horizons:offense.shockAssault", newHorizonsOffense::VENGEANCE, newHorizonsOffense::NO_QUARTER}));
	begin();
	// 10 Swordsmen on 3 unhurt Swordsmen (90 health; a quarter is 22.5), Expert Offense: 0.95 x
	// 1.30 = 1.235; the answer 0.95.
	// Least: 50 x 1.235 = 61, 2 die, 29 left: not below 22.5, so they answer: one alive, 7 x 0.95
	// = 6, none.
	// Most: 70 x 1.235 = 86, 2 die, 4 left: below 22.5, no answer.
	check(Row{"core:swordsman", "core:swordsman", 10, 3, false, "A>D 61/2; D>A 6/0", "A>D 86/2",
		{LiteralRole::PRIMARY, LiteralRole::RETALIATION}});
}

TEST_F(EngagementLiteralRulesTest, LuckWidensTheRangeAndSaysSo)
{
	startGame();
	begin();
	// 10 Swordsmen on 10, 0.95 both ways; positive Luck doubles the final damage.
	// Least, no Luck: 50 x 0.95 = 47, one dies; 9 alive answer 63 x 0.95 = 59, one dies.
	Row plain{"core:swordsman", "core:swordsman", 10, 10, false, "A>D 47/1; D>A 59/1", "",
		{LiteralRole::PRIMARY, LiteralRole::RETALIATION}};
	EXPECT_EQ(serve(plain, false), plain.low);
	// Most, Lucky (Perfect Fortune makes the attacker's strike lucky): 70 x 0.95 x 2 = 133, 4
	// die, 167 left = 6 alive; they answer 30 x 0.95 = 28, none.
	Row lucky = plain;
	lucky.high = "A>D 133/4; D>A 28/0";
	lucky.prepare = [this](CStack *, CStack * defender)
	{
		grant(defender, BonusType::NO_LUCK);
		battle()->setPerfectFortuneState(BattleSide::DEFENDER, {false, false});
	};
	fortune = engagementTest::Fortune::CERTAIN;
	EXPECT_EQ(serve(lucky, true), lucky.high);
	// The attacker at +3 Luck, the defender without: the top of the range needs Luck.
	fortune = engagementTest::Fortune::LUCKY;
	Row shownRow = plain;
	shownRow.prepare = [](CStack *, CStack * defender) { grant(defender, BonusType::NO_LUCK); };
	const auto shownRange = forecastOf(shownRow);
	ASSERT_TRUE(shownRange.spanned) << shownRange.unspanned;
	expectRange(shownRange.dealt.damage, {47, 133}, "dealt");
	expectRange(shownRange.dealt.kills, {1, 4}, "kills");
	expectRange(shownRange.taken.damage, {28, 59}, "taken");
	expectRange(shownRange.taken.kills, {0, 1}, "lost");
	EXPECT_EQ(battleSpellHitPreview::chanceNote(shownRange.dealtTop, shownRange.dealtEffect), " (with Luck)");
	EXPECT_EQ(battleSpellHitPreview::chanceNote(shownRange.takenTop, shownRange.takenEffect), "");
}

TEST_F(EngagementLiteralRulesTest, BraceStrikesAChargingAttackerFirst)
{
	startGame();
	heroDefense(defenderSideHero, 1);
	begin();
	// Brace!, hero Defense 1: an attacker that moved 3 hexes or more is struck first for
	// 50% + 5% x 1 = 55% of normal damage; the ordinary answer follows. 10 Swordsmen walk 6
	// hexes to 10 Swordsmen: 0.95 for the defender's blows, 0.925 for the attacker's, because the hero's
	// Defense counts for its creatures.
	// Least: 70 x 0.95 x 0.55 = 36, one dies, 264 left = 9 alive (top 24); 45 x 0.925 = 41, one
	// dies, 259 left = 9 alive; 63 x 0.95 = 59 on a top of 24, 2 die.
	// Most: 50 x 0.95 x 0.55 = 26, none, 274 left (top 4); 70 x 0.925 = 64, 2 die, 236 left = 8
	// alive; 40 x 0.95 = 38 on a top of 4, 2 die.
	Row row{"core:swordsman", "core:swordsman", 10, 10, false, "D>A 36/1; A>D 41/1; D>A 59/2", "D>A 26/0; A>D 64/2; D>A 38/2",
		{LiteralRole::PREEMPTIVE, LiteralRole::PRIMARY, LiteralRole::RETALIATION}};
	row.attackerHex = BattleHex(3, 5);
	row.defenderHex = BattleHex(10, 5);
	row.from = BattleHex(9, 5);
	row.prepare = [this](CStack *, CStack *) { defenderOrder(HeroCommand::BRACE); };
	check(row);
}

TEST_F(EngagementLiteralRulesTest, CleaveStrikesTheStackBesideForHalf)
{
	startGame();
	const int offense = SecondarySkill::decode(newHorizonsOffense::SKILL);
	ASSERT_GE(offense, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(offense), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({newHorizonsOffense::SKILL, "new-horizons:offense.shockAssault"});
	attackerSideHero->applyPerkSelection({newHorizonsOffense::SKILL, newHorizonsOffense::CLEAVE});
	ASSERT_TRUE(attackerSideHero->hasActivePerk(newHorizonsOffense::SKILL, newHorizonsOffense::CLEAVE));
	begin();
	// 10 Pikemen destroy 1 Pikeman, Advanced Offense: 0.975 (5 on 6) x 1.20 = 1.17; the blow loses
	// all it has, 10. Cleave then strikes the stack beside for 50% of normal damage: 10 Pikemen.
	// Least: 10 x 1.17 = 11, the Pikeman dies, 10 taken; 10 x 1.17 x 0.5 = 5, none.
	// Most: 30 x 1.17 = 35, 10 taken; 30 x 1.17 x 0.5 = 17, one dies.
	Row row{"core:pikeman", "core:pikeman", 10, 1, false, "A>D 10/1; A>B 5/0", "A>D 10/1; A>B 17/1",
		{LiteralRole::PRIMARY, LiteralRole::RETALIATION}};
	row.beside = "core:pikeman";
	row.besides = 10;
	row.besideHex = BattleHex(5, 4);
	ASSERT_EQ(BattleHex::getDistance(BattleHex(5, 5), row.besideHex), 1) << "beside the attacker";
	ASSERT_EQ(BattleHex::getDistance(BattleHex(6, 5), row.besideHex), 1) << "beside the destroyed stack";
	check(row);
}
