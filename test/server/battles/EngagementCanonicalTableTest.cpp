/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "HistoricalOrderFixture.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"


#include <sstream>

/// Canonical attacks with the packets the server must send when each side strikes at one end of
/// its damage, written out by hand from the rules, and the forecast each player must be shown.
/// Neither the server nor the forecast is the reference: each must match the literal values.
class EngagementCanonicalTableTest : public engagementTest::EngagementForecastFixture
{
protected:
	using BlowRole = battle::engagement::BlowRole;

	/// The battle uses the original eight Orders, which still have Protect, instead of the current ones.
	bool historicalOrders = false;

	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		if(!historicalOrders)
			return;
		const JsonNode file(JsonPath::builtin("config/newHorizonsCombatV3"));
		historicalOrderTest::install(*loaded, file["combat"]["heroCommands"]);
	}

	struct Row
	{
		const char * attacker;
		const char * defender;
		int attackers;
		int defenders;
		bool ranged = false;
		/// The server's packets when the attacker strikes at its least and the defender at its
		/// most: "A>D 120/3" is a blow of the attacker (A) on the defender (D) for 120 damage and
		/// 3 kills; P is a protector. Then the same with the ends swapped.
		const char * low = "";
		const char * high = "";
		/// The blows the engagement plans, in order.
		std::vector<BlowRole> roles;
		bool firstStrike = false;
		const char * protector = nullptr;
		int protectors = 0;
		/// The attacker gets no answer, and the rows end with the injuries sent back after the
		/// blows ("D>A 35/1": the defender's Fire Shield on the attacker).
		bool unanswered = false;
		int wound = 0; ///< taken from the attacker's top creature beforehand
	};

	struct Placed
	{
		CStack * attacker = nullptr;
		CStack * defender = nullptr;
		CStack * protector = nullptr;
	};

	Placed place(const Row & row)
	{
		Placed result;
		result.attacker = addStack(BattleSide::ATTACKER, creatureByName(row.attacker), BattleHex(row.ranged ? 2 : 5, 5),
			row.attackers);
		result.defender = addStack(BattleSide::DEFENDER, creatureByName(row.defender), BattleHex(row.ranged ? 13 : 6, 5),
			row.defenders);
		if(!result.attacker || !result.defender)
			return result;
		calm(result.attacker, result.defender);
		if(row.unanswered)
			blockRetaliation(result.attacker);
		if(row.wound > 0)
			spend(result.attacker, [&row](battle::CUnitState & state)
			{
				int64_t taken = row.wound;
				state.damage(taken);
			});
		if(row.firstStrike)
			grant(result.defender, BonusType::FIRST_STRIKE, 0, BonusCustomSubtype::damageTypeAll);
		if(row.protector)
		{
			result.protector = addStack(BattleSide::DEFENDER, creatureByName(row.protector), BattleHex(7, 5), row.protectors);
			if(result.protector)
			{
				calm(result.protector, result.defender);
				HeroOrderState state;
				state.command = HeroCommand::PROTECT;
				state.issuedRound = battle()->getRound();
				state.primaryTargetUnitId = result.protector->unitId();
				state.secondaryTargetUnitId = result.defender->unitId();
				battle()->setHeroOrderState(BattleSide::DEFENDER, state);
			}
		}
		return result;
	}

	void clear(const Placed & placed)
	{
		if(placed.protector)
		{
			BattleUnitsChanged pack;
			pack.battleID = BattleID(0);
			pack.changedStacks.emplace_back(placed.protector->unitId(), UnitChanges::EOperation::REMOVE);
			gameHandler->sendAndApply(pack);
		}
		remove(placed.attacker, placed.defender);
	}

	static char letter(const Placed & placed, uint32_t unit)
	{
		if(unit == placed.attacker->unitId())
			return 'A';
		if(unit == placed.defender->unitId())
			return 'D';
		return placed.protector && unit == placed.protector->unitId() ? 'P' : '?';
	}

	/// The attack resolved by the server with the attacker's blows at the top of their range
	/// and the defenders' at the bottom, or the other way round, written like a row's packets.
	std::string serve(const Row & row, bool attackerHigh)
	{
		const auto placed = place(row);
		if(!placed.attacker || !placed.defender || (row.protector && !placed.protector))
		{
			ADD_FAILURE() << "placing " << row.attacker << " and " << row.defender;
			return {};
		}
		for(auto * stack : {placed.attacker, placed.defender, placed.protector})
		{
			if(!stack)
				continue;
			const bool high = (stack == placed.attacker) == attackerHigh;
			stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
				high ? BonusType::ALWAYS_MAXIMUM_DAMAGE : BonusType::ALWAYS_MINIMUM_DAMAGE, BonusSource::OTHER, 0, BonusSourceID()));
		}
		server.attacks.clear();
		server.injuries.clear();
		EXPECT_TRUE(row.ranged ? shoot(placed.attacker, placed.defender) : attack(placed.attacker, placed.defender->getPosition()));
		std::ostringstream written;
		const auto write = [&](uint32_t from, const BattleStackAttacked & hit)
		{
			if(written.tellp() > 0)
				written << "; ";
			written << letter(placed, from) << '>' << letter(placed, hit.stackAttacked) << ' ' << hit.damageAmount << '/'
				<< hit.killedAmount;
		};
		for(const auto & made : server.attacks)
			for(const auto & hit : made.bsa)
				write(made.stackAttacking, hit);
		if(row.unanswered)
			for(const auto & injury : server.injuries)
				for(const auto & hit : injury.stacks)
					write(hit.attackerID, hit);
		clear(placed);
		return written.str();
	}

	/// What a row's packets did: by the attacker to `victim`, or by the defenders to the attacker.
	static std::pair<int64_t, int64_t> total(const std::string & packets, char actor, char victim)
	{
		std::pair<int64_t, int64_t> result;
		std::istringstream read(packets);
		std::string blow;
		while(std::getline(read, blow, ';'))
		{
			char from = 0, arrow = 0, to = 0, slash = 0;
			int64_t damage = 0, kills = 0;
			std::istringstream fields(blow);
			fields >> from >> arrow >> to >> damage >> slash >> kills;
			const bool matches = actor == 'A' ? from == 'A' && to == victim : from != 'A' && to == 'A';
			if(matches)
			{
				result.first += damage;
				result.second += kills;
			}
		}
		return result;
	}

	/// The forecast `callback` shows for the row's attack, as the battle interface asks for it.
	static battle::engagement::Forecast shown(const CBattleInfoCallback & callback, const Row & row, const CStack * attacker,
		const CStack * defender)
	{
		if(row.ranged)
			return battle::engagement::estimateVolley(callback, *attacker, *defender);
		BattleAttackInfo hit(attacker, defender, 0, false);
		hit.attackerPos = attacker->getPosition();
		return battle::engagement::estimateMelee(callback, hit);
	}

	void check(const Row & row)
	{
		SCOPED_TRACE(testing::Message() << row.attacker << " " << row.attackers << " on " << row.defender << " " << row.defenders);
		EXPECT_EQ(serve(row, false), row.low) << "the server at the attacker's least";
		EXPECT_EQ(serve(row, true), row.high) << "the server at the attacker's most";
		const auto placed = place(row);
		ASSERT_TRUE(placed.attacker && placed.defender);
		const auto * attacker = placed.attacker;
		const auto * defender = placed.defender;
		const auto description = row.ranged ? battle::engagement::rangedEngagement(*battle(), *attacker, *defender)
			: battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		std::vector<BlowRole> roles;
		for(const auto & blow : description.blows)
			roles.push_back(blow.role);
		EXPECT_EQ(roles, row.roles);
		const auto full = shown(*battle(), row, attacker, defender);
		ASSERT_TRUE(full.spanned) << full.unspanned;
		const auto dealtLow = total(row.low, 'A', 'D');
		const auto dealtHigh = total(row.high, 'A', 'D');
		const auto takenLow = total(row.low, 'D', 'A');
		const auto takenHigh = total(row.high, 'D', 'A');
		EXPECT_EQ(full.dealt.damage.min, dealtLow.first);
		EXPECT_EQ(full.dealt.damage.max, dealtHigh.first);
		EXPECT_EQ(full.dealt.kills.min, dealtLow.second);
		EXPECT_EQ(full.dealt.kills.max, dealtHigh.second);
		EXPECT_EQ(full.taken.damage.min, takenHigh.first);
		EXPECT_EQ(full.taken.damage.max, takenLow.first);
		EXPECT_EQ(full.taken.kills.min, takenHigh.second);
		EXPECT_EQ(full.taken.kills.max, takenLow.second);
		if(placed.protector)
		{
			const auto onLow = total(row.low, 'A', 'P');
			const auto onHigh = total(row.high, 'A', 'P');
			const auto shared = std::ranges::find_if(full.shared, [&](const auto & range)
				{ return range.attackers && range.victim == placed.protector->unitId(); });
			ASSERT_NE(shared, full.shared.end()) << "what the protector takes";
			EXPECT_EQ(shared->range.damage.min, onLow.first);
			EXPECT_EQ(shared->range.damage.max, onHigh.first);
			EXPECT_EQ(shared->range.kills.min, onLow.second);
			EXPECT_EQ(shared->range.kills.max, onHigh.second);
		}
		// Each player is shown the same forecast through its own callback.
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			SCOPED_TRACE(testing::Message() << "player " << player.getNum());
			const CPlayerBattleCallback view(battle(), player);
			const auto seen = shown(view, row, attacker, defender);
			EXPECT_EQ(seen.spanned, full.spanned);
			for(const auto & [a, b] : {std::pair{seen.dealt.damage, full.dealt.damage}, std::pair{seen.dealt.kills, full.dealt.kills},
				std::pair{seen.taken.damage, full.taken.damage}, std::pair{seen.taken.kills, full.taken.kills}})
			{
				EXPECT_EQ(a.min, b.min);
				EXPECT_EQ(a.max, b.max);
			}
		}
		clear(placed);
	}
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
	// 18 Marksmen at 18 Archers whose hero has Basic Archery and Counterfire: the first shot that
	// hurts is answered once this round by the Archers still alive, at (1.15 + 0.10 for Basic
	// Archery) x 0.5 for the distance, then halved: 0.3125. The second Counterfire is planned
	// but already spent.
	// Least: 36 x 0.575 = 20, 2 die; 16 alive, 48 x 0.3125 = 15, one Marksman dies; 165 left =
	// 17 alive, 34 x 0.575 = 19, one dies.
	// Most: 54 x 0.575 = 31, 3 die; 15 alive, 30 x 0.3125 = 9, none; 31 on a top Archer of 9, 3 die.
	check(Row{"core:marksman", "core:archer", 18, 18, true, "A>D 20/2; D>A 15/1; A>D 19/1", "A>D 31/3; D>A 9/0; A>D 31/3",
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
	// 10 Crusaders, who get no answer and whose top one has 12 health left, on 12 Efreet Sultans
	// (16 Attack, 14 Defense, 90 health, Fire Shield 20%): 0.925 (14 Defense on 11 Attack). Fire
	// Shield sends back 20%, rounded down, of the blow before Attack and Defense: the struck
	// damage scaled by the range's top before and after them (10 Crusaders: 80 and 74; 9: 72
	// and 66). A row's blows are pinned at one end, which pins that range too: 55 and 60 at the
	// least for 10, 49 and 54 for 9.
	// Least: 60 x 0.925 = 55, none; 12 back, the top Crusader dies; 9 alive, 54 x 0.925 = 49 on
	// a top Sultan of 35, one dies; 10 back, none.
	// Most: 80 x 0.925 = 74, none; 16 back, one dies; 9 alive, 72 x 0.925 = 66 on a top Sultan
	// of 16, one dies; 14 back, none.
	// The forecast's blows roll within 55-74 (80 before the defences at 74): at 55, 55 x 80 / 74
	// = 59 and 11 back, the top Crusader lives, and 10 strike the second blow, 55 at their least.
	// At 56, the least that sends back 12, 9 strike it, 49 at their least: 105 dealt. Taken:
	// 11 + 11 at the least, 12 + 49 x 72 / 66 = 53 and 10 back; at most 16 + 14.
	Row row{"core:crusader", "core:efreetSultan", 10, 12, false, "A>D 55/0; A>D 49/1; D>A 12/1; D>A 10/0",
		"A>D 74/0; A>D 66/1; D>A 16/1; D>A 14/0", {Role::PRIMARY, Role::PRIMARY}};
	row.unanswered = true;
	row.wound = 23;
	EXPECT_EQ(serve(row, false), row.low) << "the server at the attacker's least";
	EXPECT_EQ(serve(row, true), row.high) << "the server at the attacker's most";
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
}
