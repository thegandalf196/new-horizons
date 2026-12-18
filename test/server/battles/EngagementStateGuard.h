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
};
using Pair = std::pair<Snapshot, Snapshot>;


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
	for(const auto bonuses = bearer.getAllBonuses(Selector::all); const auto & bonus : *bonuses)
		result.effects.insert(describe(*bonus));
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
	std::vector<Pair> walked;
	const battle::engagement::BlowObserver observer = [&walked](const battle::CUnitState & a, const battle::CUnitState & d)
	{
		walked.emplace_back(snapshot(a, a), snapshot(d, d));
	};
	// With none of its rolls landing; an attack that rolls any is left out.
	const auto outcome = battle::engagement::walk(*battle, description, *attacker, *defender,
		battle::engagement::Roll::HIGH, false, 0u, &observer);
	// The chances a walk strikes only when asked to, such as Death Stare, show as a difference.
	const auto chanced = battle::engagement::walk(*battle, description, *attacker, *defender,
		battle::engagement::Roll::HIGH, true, 0u);
	if(outcome.rolls > 0 || chanced.dealt != outcome.dealt || chanced.killed != outcome.killed
		|| chanced.taken != outcome.taken || chanced.lost != outcome.lost)
	{
		++tally.skipped;
		tally.leave(outcome.rolls > 0 ? "after-hit rolls" : "a chance struck only when asked");
		return;
	}
	std::vector<Pair> struck;
	int packets = 0;
	fixture.server.beforeApply = [&](const CPackForClient & pack)
	{
		// Storm Herald's jumps travel as packets of their own, part of the blow they follow.
		const auto * attack = dynamic_cast<const BattleAttack *>(&pack);
		if(!attack || attack->rangedChainOrigin.isValid())
			return;
		if(packets++ > 0)
			struck.emplace_back(snapshot(*attacker->acquireState(), *attacker), snapshot(*defender->acquireState(), *defender));
	};
	const bool acted = act();
	fixture.server.beforeApply = {};
	ASSERT_TRUE(acted);
	++tally.guarded;
	EXPECT_EQ(static_cast<int>(walked.size()), packets) << "blows walked against packets the server sent";
	// What each blow after the first meets; the first meets the units as they stand.
	for(size_t blow = 1; blow < std::min(walked.size(), struck.size() + 1); ++blow)
	{
		SCOPED_TRACE(testing::Message() << "blow " << blow);
		EXPECT_EQ(difference(walked[blow].first, struck[blow - 1].first), "") << "attacker";
		EXPECT_EQ(difference(walked[blow].second, struck[blow - 1].second), "") << "defender";
	}
}
}
