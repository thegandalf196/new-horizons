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

TEST_F(EngagementLiteralRulesTest, BulwarkReflectionMatchesTheLiteralTable)
{
	startGame();
	// Advanced Bulwark of the Mire, hero Defense 20: a Defending stack takes 7.5% + 0.15% x 20 =
	// 10.5% less physical damage, a later layer than Attack and Defense (the damage is rounded
	// down after each), strikes the first melee attacker first for 75% of its normal damage, and
	// sends back 25%, rounded down, of the melee damage it actually received. Defending adds 20%
	// to Creature Defense: 11 x 1.2 = 13.2, 13.
	const int bulwark = SecondarySkill::decode("new-horizons:bulwarkOfTheMire");
	ASSERT_GE(bulwark, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(bulwark), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	heroDefense(defenderSideHero, 20);
	begin();
	// 10 Swordsmen on 10 Swordsmen that Defend. The Bulwark strike: 0.95 (9 on 11) x 0.75; the
	// blow: 0.90 (9 on 13), then x 0.895; the answer 0.95.
	// Least: 70 x 0.7125 = 49, one Swordsman dies, 251 left = 9 alive (top 11); 45 x 0.90 = 40,
	// x 0.895 = 35, one dies, 265 left = 9 alive; they answer 63 x 0.95 = 59, 192 left = 7 alive,
	// 2 die; 25% of 35 = 8 back, 184 left, none. (The kills are the same whichever of the
	// answer and the reflection comes first.)
	// Most: 50 x 0.7125 = 35, one dies, 265 left (top 25); 63 x 0.90 = 56, x 0.895 = 50, one dies,
	// 250 left = 9 alive; they answer 45 x 0.95 = 42, 223 left = 8 alive, one dies; 25% of 50 =
	// 12 back, 211 left, none.
	Row row{"core:swordsman", "core:swordsman", 10, 10, false, "D>A 49/1; A>D 35/1; D>A 59/2; D>A 8/0",
		"D>A 35/1; A>D 50/1; D>A 42/1; D>A 12/0", {LiteralRole::PREEMPTIVE, LiteralRole::PRIMARY, LiteralRole::RETALIATION}};
	row.injuries = true;
	row.prepare = [this](CStack *, CStack * defender)
	{
		battle()->activeStack = defender->unitId();
		EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(BattleSide::DEFENDER),
			BattleAction::makeDefend(defender))) << "the Swordsmen Defend";
	};
	EXPECT_EQ(serve(row, false), row.low) << "the server at the attacker's least";
	EXPECT_EQ(serve(row, true), row.high) << "the server at the attacker's most";
	// The walks also take the first blow at its most with the rest at their least: the strike
	// 49 leaves 251 (top 11); 50 dealt, 250 left = 9 alive; 12 back kills the top 11 and takes 1
	// more (239, top 29); the answer 59, 180 left, 2 die. Taken 49 + 12 + 59 = 120, 4 lost. And
	// all at their least: 35 + 8 + 42 = 85; 265 - 8 = 257, - 42 = 215 = 8 alive: 2 lost.
	// A strike before the first blow, in an engagement that sends damage back, is not shown:
	// the player sees the plain estimate, but the walks hold those values.
	{
		const auto placed = place(row);
		ASSERT_TRUE(placed.attacker && placed.defender);
		const auto description = battle::engagement::meleeEngagement(*battle(), *placed.attacker, *placed.defender,
			{placed.attacker->getPosition()});
		const auto walked = battle::engagement::forecast(*battle(), description, *placed.attacker, *placed.defender);
		EXPECT_FALSE(walked.spanned);
		EXPECT_EQ(walked.unspanned, battle::engagement::BEFORE_FIRST_BLOW);
		expectRange(walked.dealt.damage, {35, 50}, "walked dealt");
		expectRange(walked.dealt.kills, {1, 1}, "walked kills");
		expectRange(walked.taken.damage, {85, 120}, "walked taken");
		expectRange(walked.taken.kills, {2, 4}, "walked lost");
		clear(placed);
	}
	// Once its strike is spent, the stack only sends damage back, and the forecast is shown.
	// Least: 50 x 0.90 = 45, x 0.895 = 40, one dies, 260 left = 9 alive; 10 back, none; they
	// answer 63 x 0.95 = 59, 290 - 59 = 231 = 8 alive, 2 die.
	// Most: 70 x 0.90 = 63, x 0.895 = 56, one dies, 244 left = 9 alive; 14 back, none, 286 left
	// (top 16); they answer 45 x 0.95 = 42, 244 left = 9 alive, one dies.
	// The forecast's corners: 56 dealt, 14 back and the answer at its most, 59: 73 taken, 286 -
	// 59 = 227 = 8 alive, 2 lost; 40 dealt, 10 back and 42: 52 taken, 248 left, one lost.
	Row spent{"core:swordsman", "core:swordsman", 10, 10, false, "A>D 40/1; D>A 59/2; D>A 10/0", "A>D 56/1; D>A 42/1; D>A 14/0",
		{LiteralRole::PRIMARY, LiteralRole::RETALIATION}};
	spent.injuries = true;
	spent.prepare = [this, defend = row.prepare](CStack * attacker, CStack * defender)
	{
		defend(attacker, defender);
		spend(defender, [](battle::CUnitState & state) { state.bulwarkPreemptiveUsed = true; });
	};
	EXPECT_EQ(serve(spent, false), spent.low) << "the server at the attacker's least";
	EXPECT_EQ(serve(spent, true), spent.high) << "the server at the attacker's most";
	const auto shownRange = forecastOf(spent);
	ASSERT_TRUE(shownRange.spanned) << shownRange.unspanned;
	expectRange(shownRange.dealt.damage, {40, 56}, "dealt");
	expectRange(shownRange.dealt.kills, {1, 1}, "kills");
	expectRange(shownRange.taken.damage, {52, 73}, "taken");
	expectRange(shownRange.taken.kills, {1, 2}, "lost");
}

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
	heroDefense(defenderSideHero, 20);
	begin();
	// Brace!, hero Defense 20: an attacker that moved 3 hexes or more is struck first for
	// 50% + 0.25% x 20 = 55% of normal damage; the ordinary answer follows. 10 Swordsmen walk 6
	// hexes to 10 Swordsmen, 0.95 both ways.
	// Least: 70 x 0.95 x 0.55 = 36, one dies, 264 left = 9 alive (top 24); 45 x 0.95 = 42, one
	// dies, 258 left = 9 alive; 63 x 0.95 = 59 on a top of 24, 2 die.
	// Most: 50 x 0.95 x 0.55 = 26, none, 274 left (top 4); 70 x 0.95 = 66, 2 die, 234 left = 8
	// alive; 40 x 0.95 = 38 on a top of 4, 2 die.
	Row row{"core:swordsman", "core:swordsman", 10, 10, false, "D>A 36/1; A>D 42/1; D>A 59/2", "D>A 26/0; A>D 66/2; D>A 38/2",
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
