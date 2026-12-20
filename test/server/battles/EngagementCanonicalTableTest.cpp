/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementCanonicalTableFixture.h"

class EngagementCanonicalTableTest : public engagementTest::CanonicalTableFixture
{
};

using Role = battle::engagement::BlowRole;

// The arithmetic of every row, from the rules the game ships:
//  - A blow deals (damage per creature x creatures alive) x factor, rounded down, at least 1.
//  - The factor is 1 + 0.05 per point of Attack above the target's Defense, or 1 - 0.025 per
//    point of Defense above the Attack. A shot at more than 10 hexes halves it (the shooters
//    here stand 11 hexes away). None of the stacks here has a Resistance.
//  - Kills: the top creature dies at the health it has left, each further one at full health.
//  - Each stack is within its hero's Leadership (1625), so it strikes at full strength.
// Stats as loaded (damage, Attack, Defense, health): Swordsman 5-7 9 11 30, Crusader 6-8 11 12
// 35 (strikes twice), Pikeman 1-3 5 6 10, Royal Griffin 9-12 15 15 55, Hobgoblin Wolf Rider 3-4
// 8 5 10 (strikes twice), Gnoll 2-3 3 5 6, Marksman and Archer 2-3 7 4 10 (Marksmen shoot
// twice), Grand Elf 3-5 10 6 15 (shoots twice).

TEST_F(EngagementCanonicalTableTest, ForecastEndsMatchTheLiteralTable)
{
	startGame();
	startBattle();
	beginCombat();
	const std::array rows{
		// 10 Swordsmen on 10, factor 0.95 both ways.
		// Least: 50 x 0.95 = 47, one dies; 253 left = 9 alive, 63 x 0.95 = 59, one dies.
		// Most: 70 x 0.95 = 66, two die; 234 left = 8 alive, 40 x 0.95 = 38, one dies.
		Row{"core:swordsman", "core:swordsman", 10, 10, false, "A>D 47/1; D>A 59/1", "A>D 66/2; D>A 38/1",
			{Role::PRIMARY, Role::RETALIATION}},
		// 10 Crusaders on 27 Pikemen: 1.25 (11 on 6); the answer 0.825 (5 on 12).
		// Least: 60 x 1.25 = 75, 7 die; 195 left = 20 alive, 60 x 0.825 = 49, one Crusader
		// dies; 301 left = 9 alive, 54 x 1.25 = 67 on a top Pikeman of 5, 7 die.
		// Most: 80 x 1.25 = 100, 10 die; 17 alive, 17 x 0.825 = 14, none; 80 x 1.25 = 100, 10 die.
		Row{"core:crusader", "core:pikeman", 10, 27, false, "A>D 75/7; D>A 49/1; A>D 67/7", "A>D 100/10; D>A 14/0; A>D 100/10",
			{Role::PRIMARY, Role::RETALIATION, Role::PRIMARY}},
		// 10 Swordsmen on 7 Royal Griffins: 0.85 (9 on 15); the answer 1.2 (15 on 11).
		// Least: 50 x 0.85 = 42, none; 7 alive, 84 x 1.2 = 100, 3 Swordsmen die.
		// Most: 70 x 0.85 = 59, one dies; 326 left = 6 alive, 54 x 1.2 = 64, 2 die.
		Row{"core:swordsman", "core:royalGriffin", 10, 7, false, "A>D 42/0; D>A 100/3", "A>D 59/1; D>A 64/2",
			{Role::PRIMARY, Role::RETALIATION}},
		// 18 Wolf Riders on 29 Gnolls: 1.15 (8 on 5); the answer 0.95 (3 on 5).
		// Least: 54 x 1.15 = 62, 10 die; 112 left = 19 alive, 57 x 0.95 = 54, 5 Riders die;
		// 126 left = 13 alive, 39 x 1.15 = 44 on a top Gnoll of 4, 7 die.
		// Most: 72 x 1.15 = 82, 13 die; 92 left = 16 alive, 32 x 0.95 = 30, 3 die; 15 alive,
		// 60 x 1.15 = 69 on a top Gnoll of 2, 12 die.
		Row{"core:hobgoblinWolfRider", "core:gnoll", 18, 29, false, "A>D 62/10; D>A 54/5; A>D 44/7",
			"A>D 82/13; D>A 30/3; A>D 69/12", {Role::PRIMARY, Role::RETALIATION, Role::PRIMARY}},
		// 27 Pikemen on 10 Crusaders: 0.825; the answer 1.25 (a retaliation is one blow).
		// Least: 27 x 0.825 = 22, none; 10 alive, 80 x 1.25 = 100, 10 Pikemen die.
		// Most: 81 x 0.825 = 66, one dies; 284 left = 9 alive, 54 x 1.25 = 67, 6 die.
		Row{"core:pikeman", "core:crusader", 27, 10, false, "A>D 22/0; D>A 100/10", "A>D 66/1; D>A 67/6",
			{Role::PRIMARY, Role::RETALIATION}},
		// 18 Marksmen at 18 Archers: 1.15 x 0.5 = 0.575; Archers do not answer.
		// Least: 36 x 0.575 = 20, 2 die; the Marksmen are still 18, so 20 again, 2 die.
		// Most: 54 x 0.575 = 31, 3 die; on a top Archer of 9, 31 again, 3 die.
		Row{"core:marksman", "core:archer", 18, 18, true, "A>D 20/2; A>D 20/2", "A>D 31/3; A>D 31/3",
			{Role::PRIMARY, Role::PRIMARY}},
		// 11 Grand Elves at 10 Swordsmen: 0.975 x 0.5 = 0.4875 (10 on 11).
		// Least: 33 x 0.4875 = 16, none; 16 again on a top Swordsman of 14, one dies.
		// Most: 55 x 0.4875 = 26, none; 26 again on a top Swordsman of 4, one dies.
		Row{"core:grandElf", "core:swordsman", 11, 10, true, "A>D 16/0; A>D 16/1", "A>D 26/0; A>D 26/1",
			{Role::PRIMARY, Role::PRIMARY}},
		// 10 Swordsmen on 27 Pikemen with First Strike: the Pikemen strike first at 0.85 (5 on
		// 11); the Swordsmen at 1.15 (9 on 6), and get no answer.
		// Least: 81 x 0.85 = 68, 2 Swordsmen die; 232 left = 8 alive, 40 x 1.15 = 46, 4 die.
		// Most: 27 x 0.85 = 22, none; 70 x 1.15 = 80, 8 die.
		Row{"core:swordsman", "core:pikeman", 10, 27, false, "D>A 68/2; A>D 46/4", "D>A 22/0; A>D 80/8",
			{Role::FIRST_STRIKE, Role::PRIMARY}, true},
	};
	for(const auto & row : rows)
		check(row);
}

TEST_F(EngagementCanonicalTableTest, CounterfireMatchesTheLiteralTable)
{
	startGame();
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	startBattle();
	beginCombat();
	// 18 Marksmen at 19 Archers whose hero has Basic Archery and Counterfire: the first shot that
	// hurts is answered once this round by the Archers still alive at 1.15 (7 on 4) with Basic
	// Archery's +10% added to it, 1.25, x 0.5 for the distance, then halved: 0.3125. Multiplied
	// instead, 1.15 x 1.10 = 1.265, it would be 0.31625: 51 x 0.31625 = 16.1, 16, not 15. The
	// written rules do not say which; the row pins the addition the game makes, so that a change
	// either way shows here. The second Counterfire is planned but already spent.
	// Least: 36 x 0.575 = 20, 2 die, 17 alive; 51 x 0.3125 = 15.9, 15, one Marksman dies; 165
	// left = 17 alive, 34 x 0.575 = 19, one dies.
	// Most: 54 x 0.575 = 31, 3 die, 159 left = 16 alive; 32 x 0.3125 = 10, one Marksman dies; 17
	// alive, 51 x 0.575 = 29 on a top Archer of 9, 3 die.
	check(Row{"core:marksman", "core:archer", 18, 19, true, "A>D 20/2; D>A 15/1; A>D 19/1", "A>D 31/3; D>A 10/1; A>D 29/3",
		{Role::PRIMARY, Role::COUNTERFIRE, Role::PRIMARY, Role::COUNTERFIRE}});
}

TEST_F(EngagementCanonicalTableTest, AProtectRedirectMatchesTheLiteralTable)
{
	historicalOrders = true;
	startGame();
	startBattle();
	beginCombat();
	// 10 Crusaders on 10 Swordsmen whom 27 Pikemen Protect: the Pikemen take the first blow,
	// 1.25 (11 on 6) less the Order's 5% for an intercepted blow, and answer it at 0.825 (5 on
	// 12); the second blow falls on the Swordsmen at 1.0 (11 on 11).
	// Least: 60 x 1.25 = 75, x 0.95 = 71, 7 die; 199 left = 20 alive, 60 x 0.825 = 49, one
	// Crusader dies; 9 alive, 54 on the Swordsmen, one dies.
	// Most: 80 x 1.25 = 100, x 0.95 = 95, 9 die; 175 left = 18 alive, 18 x 0.825 = 14, none;
	// 80 on the Swordsmen, 2 die.
	Row row{"core:crusader", "core:swordsman", 10, 10, false, "A>P 71/7; P>A 49/1; A>D 54/1", "A>P 95/9; P>A 14/0; A>D 80/2",
		{Role::PRIMARY, Role::RETALIATION, Role::PRIMARY}};
	row.protector = "core:pikeman";
	row.protectors = 27;
	check(row);
}

TEST_F(EngagementCanonicalTableTest, FireShieldAgainstADoubleAttackerMatchesTheLiteralTable)
{
	startGame();
	startBattle();
	beginCombat();
	// 10 Crusaders (base Attack 10 from Mods/new-horizons/Content/config/creatures/castle.json + 1
	// native Grass terrain = 11), who get no answer and whose top one has 12 health left, on 12
	// Efreet Sultans (16 Attack, 14 Defense, 90 health, Fire Shield 20%): 0.925 (14 Defense on 11
	// Attack). Fire Shield sends back 20%, rounded down, of the blow before Attack and Defense: the
	// struck damage scaled by the range's top before and after them (10 Crusaders: 80 and 74; 9: 72
	// and 66).
	// The forecast's blows roll within 55-74 (80 before the defences at 74): at 55, 55 x 80 / 74
	// = 59 and 11 back, the top Crusader lives, and 10 strike the second blow, 55 at their least.
	// At 56, the least that sends back 12, 9 strike it, 49 at their least: 105 dealt. Taken:
	// 11 + 11 at the least, 12 + 49 x 72 / 66 = 53 and 10 back; at most 16 + 14.
	// Both forecast and seeded server runs use this same unpinned setup so the row checks containment.
	Row row{"core:crusader", "core:efreetSultan", 10, 12, false, "", "", {Role::PRIMARY, Role::PRIMARY}};
	row.unanswered = true;
	row.wound = 23;
	const auto placed = place(row);
	ASSERT_TRUE(placed.attacker && placed.defender);
	const auto full = shown(*battle(), row, placed.attacker, placed.defender);
	ASSERT_TRUE(full.spanned) << full.unspanned;
	EXPECT_EQ(full.dealt.damage.min, 105);
	EXPECT_EQ(full.dealt.damage.max, 140);
	EXPECT_EQ(full.dealt.kills.min, 1);
	EXPECT_EQ(full.dealt.kills.max, 1);
	// What comes back grows with the attacker's blows: the least taken is at its least.
	EXPECT_EQ(full.taken.damage.min, 22);
	EXPECT_EQ(full.taken.damage.max, 30);
	EXPECT_EQ(full.taken.kills.min, 1);
	EXPECT_EQ(full.taken.kills.max, 1);
	clear(placed);
	for(int s = 1; s <= 40; ++s)
	{
		gameHandler->randomizer->setSeed(s);
		const auto run = place(row);
		ASSERT_TRUE(run.attacker && run.defender);
		const int64_t dHp0 = run.defender->getAvailableHealth(), dCnt0 = run.defender->getCount();
		const int64_t aHp0 = run.attacker->getAvailableHealth(), aCnt0 = run.attacker->getCount();
		ASSERT_TRUE(attack(run.attacker, run.defender->getPosition()));
		const int64_t dealt = dHp0 - run.defender->getAvailableHealth();
		const int64_t killed = dCnt0 - run.defender->getCount();
		const int64_t taken = aHp0 - run.attacker->getAvailableHealth();
		const int64_t lost = aCnt0 - run.attacker->getCount();
		EXPECT_GE(dealt, full.dealt.damage.min) << "seed " << s;
		EXPECT_LE(dealt, full.dealt.damage.max) << "seed " << s;
		EXPECT_GE(killed, full.dealt.kills.min) << "seed " << s;
		EXPECT_LE(killed, full.dealt.kills.max) << "seed " << s;
		EXPECT_GE(taken, full.taken.damage.min) << "seed " << s;
		EXPECT_LE(taken, full.taken.damage.max) << "seed " << s;
		EXPECT_GE(lost, full.taken.kills.min) << "seed " << s;
		EXPECT_LE(lost, full.taken.kills.max) << "seed " << s;
		clear(run);
	}
}
