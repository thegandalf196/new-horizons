/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BattleTestFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsToxicSting.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/json/JsonNode.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"

#include <gtest/gtest.h>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <sstream>

/// After every blow of an attack a forecast walks, the two units are as the server leaves them:
/// the state each saves and the effects each holds, with their sources and durations. A writer of
/// unit state the walk does not share shows up here as a difference.
namespace engagementGuard
{
struct Snapshot
{
	std::string fields;
	std::set<std::string> effects;
	bool alive = false;
};


/// An effect by what tells it apart: type, subtype, source, source id, duration, turns,
/// value, its kind of value and its stacking group.
inline std::string describe(const Bonus & bonus)
{
	return std::to_string(static_cast<int>(bonus.type)) + "/" + std::to_string(bonus.subtype.getNum()) + " src "
		+ std::to_string(static_cast<int>(bonus.source)) + ":" + std::to_string(bonus.sid.getNum()) + " dur "
		+ std::to_string(bonus.duration) + "x" + std::to_string(bonus.turnsRemain) + " val " + std::to_string(bonus.val)
		+ "/" + std::to_string(static_cast<int>(bonus.valType)) + " " + bonus.stacking;
}

inline Snapshot snapshot(const battle::CUnitState & unit, const battle::Unit & bearer)
{
	Snapshot result;
	result.fields = const_cast<battle::CUnitState &>(unit).save().toCompactString();
	result.alive = unit.alive();
	for(const auto bonuses = bearer.getAllBonuses(Selector::all); const auto & bonus : *bonuses)
		result.effects.insert(describe(*bonus));
	return result;
}

/// Every unit of the battle by id.
using Units = std::map<uint32_t, Snapshot>;

/// The living units of `battle` and the ones named in `always`: the walk's copy where `copy` has
/// one (living or not), else the live unit.
inline Units units(const BattleInfo & battle, const battle::engagement::WalkedLookup & copy,
	std::initializer_list<uint32_t> always)
{
	Units result;
	for(const auto & stack : battle.stacks)
	{
		const auto id = stack->unitId();
		if(const auto * walked = copy(id))
			result.emplace(id, snapshot(*walked, *walked));
		else if(stack->alive() || std::ranges::find(always, id) != always.end())
			result.emplace(id, snapshot(*stack->acquireState(), *stack));
	}
	return result;
}

/// The differing effects, for a readable failure.
inline std::string difference(const Snapshot & walked, const Snapshot & server)
{
	std::string result;
	for(const auto & effect : walked.effects)
		if(!server.effects.contains(effect))
			result += "\n walk only: " + effect;
	for(const auto & effect : server.effects)
		if(!walked.effects.contains(effect))
			result += "\n server only: " + effect;
	if(walked.fields != server.fields)
	{
		// The saved state line by line, each line with the path of keys above it.
		const auto lines = [](const std::string & text)
		{
			std::multiset<std::string> found;
			std::vector<std::string> path;
			std::istringstream in(text);
			for(std::string line; std::getline(in, line);)
			{
				const auto start = line.find_first_not_of('\t');
				const auto depth = start == std::string::npos ? 0 : start;
				path.resize(std::min(path.size(), depth > 0 ? depth - 1 : 0));
				std::string full;
				for(const auto & part : path)
					full += part + ".";
				const auto key = line.find("\" :");
				if(key != std::string::npos)
					path.push_back(line.substr(depth, key + 1 - depth));
				// The retaliations' total is a latch of the largest total read this round: it tells
				// what a server read happened to observe, not what the next blow meets.
				auto value = std::regex_replace(line.substr(std::min(line.size(), depth)),
					std::regex(R"("totalCache" : -?\d+,?)"), "");
				std::erase(value, ' ');
				found.insert(full + value);
			}
			return found;
		};
		const auto walkLines = lines(walked.fields);
		const auto serverLines = lines(server.fields);
		for(const auto & line : walkLines)
			if(!serverLines.contains(line))
				result += "\n walk only field: " + line;
		for(const auto & line : serverLines)
			if(!walkLines.contains(line))
				result += "\n server only field: " + line;
	}
	return result;
}

/// What the guards of one test compared and left out.
struct Tally
{
	int guarded = 0; ///< attacks compared so far
	int skipped = 0; ///< attacks left out: not described, or with a chance in them
	std::string label; ///< names the next attack in `left`
	/// The attacks left out, or whose forecast is not shown, by cause.
	std::map<std::string, std::set<std::string>> left;
	void leave(const std::string & cause)
	{
		left[cause].insert(label);
	}
	/// `left` written as the initializer a test compares it with.
	std::string written() const
	{
		std::string result;
		for(const auto & [cause, labels] : left)
		{
			result += "\n\t\t{\"" + cause + "\", {";
			for(const auto & label : labels)
				result += "\n\t\t\t\"" + label + "\",";
			result += "}},";
		}
		return result;
	}
};

/// The units' health as the walk's last blow leaves them against what the server's action left.
inline void compareHealth(const Units & last, const Units & end)
{
	for(const auto & [unit, server] : end)
	{
		const auto found = last.find(unit);
		std::string health;
		if(found != last.end())
		{
			std::istringstream lines(difference(found->second, server));
			for(std::string line; std::getline(lines, line);)
				if(line.find("\"health\"") != std::string::npos)
					health += "\n" + line;
		}
		EXPECT_EQ(health, "") << "unit " << unit << " after the last blow";
	}
}

/// Every unit as one blow meets it in the walk against the server's packet.
inline void compareBlow(const BattleInfo & battle, const CStack * attacker, const CStack * defender, const Units & walked,
	const Units & struck)
{
	for(const auto & [unit, server] : struck)
	{
		const auto found = walked.find(unit);
		const auto * stack = battle.battleGetStackByID(unit, false);
		const auto role = unit == attacker->unitId() ? std::string("attacker") : unit == defender->unitId()
			? std::string("defender") : "unit " + std::to_string(unit) + (stack && stack->unitType() ? " " + stack->unitType()->getJsonKey() : "");
		if(found == walked.end())
			ADD_FAILURE() << role << " appeared on the server only";
		else
			EXPECT_EQ(difference(found->second, server), "") << role;
	}
	for(const auto & [unit, copy] : walked)
		if(!struck.contains(unit))
			EXPECT_FALSE(copy.alive) << "unit " << unit << " lives in the walk only";
}

/// Walks `description` at the high end, then lets the server resolve it, both at maximum damage.
template<typename Act>
void guard(BattleTestFixture & fixture, const battle::engagement::Engagement & description, CStack * attacker,
	CStack * defender, Act && act, Tally & tally)
{
	auto * battle = fixture.battle();
	// Only an attack with no chance in it: the walk at the high end without chances is then
	// what the server resolves. The chances are pinned by the forecast tests.
	// Toxic Sting's chance poisons for the victim's activation; no blow of the attack reads it.
	const auto stings = [battle](const CStack * striker, const CStack * struck)
	{
		return newHorizonsToxicSting::chancePercent(*battle, BattleAttackInfo(striker, struck, 0, false)) > 0;
	};
	const auto cause = !description.supported() ? description.unsupported
		: attacker->hasBonusOfType(BonusType::DOUBLE_DAMAGE_CHANCE) || defender->hasBonusOfType(BonusType::DOUBLE_DAMAGE_CHANCE)
			? std::string("a double damage chance")
		: stings(attacker, defender) || stings(defender, attacker) ? std::string("a Toxic Sting chance") : std::string();
	if(!cause.empty())
	{
		++tally.skipped;
		tally.leave(cause);
		return;
	}
	if(const auto shown = battle::engagement::forecast(*battle, description, *attacker, *defender); !shown.spanned)
		tally.leave("not shown: " + shown.unspanned);
	BattleTestFixture::forceMaximumDamage(attacker);
	BattleTestFixture::forceMaximumDamage(defender);
	// Every unit of the battle, each as the walk has it (its copy, or the live unit it has not
	// touched) and as the server's packets leave it: a blow's further victims and a unit an
	// effect reaches beside the attack are compared as the two are.
	std::vector<Units> walked;
	const battle::engagement::BlowObserver observer = [&walked, battle](const battle::CUnitState &,
		const battle::CUnitState &, const battle::engagement::WalkedLookup & copy)
	{
		walked.push_back(units(*battle, copy, {}));
	};
	// With none of its rolls landing; an attack that rolls any is left out.
	const auto outcome = battle::engagement::walk(*battle, description, *attacker, *defender,
		battle::engagement::Roll::HIGH, false, 0u, &observer);
	// The chances a walk strikes only when asked to, such as Death Stare, show as a difference.
	const auto chanced = battle::engagement::walk(*battle, description, *attacker, *defender,
		battle::engagement::Roll::HIGH, true, 0u);
	// A unit the server raised again meets the blows after it, which the walk does not follow.
	if(outcome.rose || outcome.rolls > 0 || chanced.dealt != outcome.dealt || chanced.killed != outcome.killed
		|| chanced.taken != outcome.taken || chanced.lost != outcome.lost)
	{
		++tally.skipped;
		tally.leave(outcome.rose ? battle::engagement::RISES_AGAIN
			: outcome.rolls > 0 ? "after-hit rolls" : "a chance struck only when asked");
		return;
	}
	std::vector<Units> struck;
	std::optional<Units> end;
	int packets = 0;
	fixture.server.beforeApply = [&](const CPackForClient & pack)
	{
		// The action is over: what follows (the next unit's activation) is no part of it.
		if(dynamic_cast<const EndAction *>(&pack) && !end)
			end = units(*battle, [](uint32_t) -> const battle::CUnitState * { return nullptr; },
				{attacker->unitId(), defender->unitId()});
		// Storm Herald's jumps travel as packets of their own, part of the blow they follow.
		const auto * attack = dynamic_cast<const BattleAttack *>(&pack);
		if(!attack || attack->rangedChainOrigin.isValid())
			return;
		if(packets++ > 0)
			struck.push_back(units(*battle, [](uint32_t) -> const battle::CUnitState * { return nullptr; },
				{attacker->unitId(), defender->unitId()}));
	};
	const bool acted = act();
	fixture.server.beforeApply = {};
	ASSERT_TRUE(acted);
	++tally.guarded;
	ASSERT_FALSE(walked.empty());
	ASSERT_TRUE(end.has_value()) << "the action ended";
	// What the last blow left: the units' health when the action ends, which no effect after
	// the blows (in these attacks, none moves or burns a unit) changes.
	const auto last = std::move(walked.back());
	walked.pop_back();
	compareHealth(last, *end);
	EXPECT_EQ(static_cast<int>(walked.size()), packets) << "blows walked against packets the server sent";
	// What each blow after the first meets; the first meets the units as they stand.
	for(size_t blow = 1; blow < std::min(walked.size(), struck.size() + 1); ++blow)
	{
		SCOPED_TRACE(testing::Message() << "blow " << blow);
		compareBlow(*battle, attacker, defender, walked[blow], struck[blow - 1]);
	}
}
}
