/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "EngagementForecastFixture.h"
#include "HistoricalOrderFixture.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"

#include <sstream>

namespace engagementTest
{
/// Canonical attacks with the packets the server must send when each side strikes at one end of
/// its damage, written out by hand from the rules, and the forecast each player must be shown.
/// Neither the server nor the forecast is the reference: each must match the literal values.
class CanonicalTableFixture : public EngagementForecastFixture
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
		/// The rows also list what the server sent back or dealt outside the blows' own packets
		/// (Bulwark's reflection, Rain of Arrows), after the blows.
		bool injuries = false;
		/// Where the attacker stands and, for a move before the blow, the hex it strikes from.
		BattleHex attackerHex = BattleHex::INVALID;
		BattleHex defenderHex = BattleHex::INVALID;
		BattleHex from = BattleHex::INVALID;
		/// A further unit of the defender's side (B in the rows), beside the defender.
		const char * beside = nullptr;
		int besides = 0;
		BattleHex besideHex = BattleHex::INVALID;
		/// Run once the units are placed and calmed.
		std::function<void(CStack * attacker, CStack * defender)> prepare;
	};

	struct Placed
	{
		CStack * attacker = nullptr;
		CStack * defender = nullptr;
		CStack * protector = nullptr;
		CStack * beside = nullptr;
	};

	Placed place(const Row & row)
	{
		Placed result;
		result.attacker = addStack(BattleSide::ATTACKER, creatureByName(row.attacker),
			row.attackerHex.isValid() ? row.attackerHex : BattleHex(row.ranged ? 6 : 5, 5), row.attackers);
		result.defender = addStack(BattleSide::DEFENDER, creatureByName(row.defender),
			row.defenderHex.isValid() ? row.defenderHex : BattleHex(row.ranged ? 13 : 6, 5), row.defenders);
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
		if(row.beside)
		{
			result.beside = addStack(BattleSide::DEFENDER, creatureByName(row.beside), row.besideHex, row.besides);
			if(result.beside)
				calm(result.beside, result.defender);
		}
		if(row.prepare)
			row.prepare(result.attacker, result.defender);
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
		for(const auto * further : {placed.protector, placed.beside})
		{
			if(!further || !battle()->battleGetUnitByID(further->unitId()))
				continue;
			BattleUnitsChanged pack;
			pack.battleID = BattleID(0);
			pack.changedStacks.emplace_back(further->unitId(), UnitChanges::EOperation::REMOVE);
			gameHandler->sendAndApply(pack);
		}
		remove(placed.attacker, placed.defender);
	}

	/// The hexes walked to `row.from`, 0 without a move.
	int distanceOf(const Row & row, const CStack * attacker) const
	{
		return row.from.isValid() ? static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[row.from.toInt()]) : 0;
	}

	static char letter(const Placed & placed, uint32_t unit)
	{
		if(unit == placed.attacker->unitId())
			return 'A';
		if(unit == placed.defender->unitId())
			return 'D';
		if(placed.beside && unit == placed.beside->unitId())
			return 'B';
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
		for(auto * stack : {placed.attacker, placed.defender, placed.protector, placed.beside})
		{
			if(!stack)
				continue;
			const bool high = (stack == placed.attacker) == attackerHigh;
			stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
				high ? BonusType::ALWAYS_MAXIMUM_DAMAGE : BonusType::ALWAYS_MINIMUM_DAMAGE, BonusSource::OTHER, 0, BonusSourceID()));
		}
		server.attacks.clear();
		server.injuries.clear();
		if(row.from.isValid())
		{
			battle()->activeStack = placed.attacker->unitId();
			EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(placed.attacker->unitSide()),
				BattleAction::makeMeleeAttack(placed.attacker, placed.defender->getPosition(), row.from)));
		}
		else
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
		if(row.unanswered || row.injuries)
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
	battle::engagement::Forecast shown(const CBattleInfoCallback & callback, const Row & row, const CStack * attacker,
		const CStack * defender) const
	{
		if(row.ranged)
			return battle::engagement::estimateVolley(callback, *attacker, *defender);
		BattleAttackInfo hit(attacker, defender, distanceOf(row, attacker), false);
		hit.attackerPos = row.from.isValid() ? row.from : attacker->getPosition();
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
			: battle::engagement::meleeEngagement(*battle(), *attacker, *defender,
				{row.from.isValid() ? row.from : attacker->getPosition(), distanceOf(row, attacker)});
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
		for(const auto & [further, letter] : {std::pair{placed.protector, 'P'}, std::pair{placed.beside, 'B'}})
		{
			if(!further)
				continue;
			const auto onLow = total(row.low, 'A', letter);
			const auto onHigh = total(row.high, 'A', letter);
			const auto shared = std::ranges::find_if(full.shared, [&](const auto & range)
				{ return range.attackers && range.victim == further->unitId(); });
			ASSERT_NE(shared, full.shared.end()) << "what the further unit " << letter << " takes";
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

}
