/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RoundOutlook.h"
#include "AttackForecast.h"
#include "HeroActions.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"

#include <limits>

namespace horizonsCombat
{
namespace
{
bool canAct(const battle::Unit & unit)
{
	return !unit.hasBonusOfType(BonusType::NOT_ACTIVE) && !unit.hasBonusOfType(BonusType::SIEGE_WEAPON);
}

/// A shooter looks for the best stack in reach, everyone else for the nearest.
const battle::Unit * likelyPrey(const CPlayerBattleCallback & battle, const StackOutlook & self, const std::vector<StackOutlook> & all)
{
	const battle::Unit * best = nullptr;
	double score = -std::numeric_limits<double>::infinity();
	for(const auto & other : all)
	{
		if(other.mine == self.mine || other.unit->isInvincible())
			continue;
		if(self.shoots && !battle.battleCanShoot(self.unit, other.unit->getPosition()))
			continue;
		const double value = self.shoots ? healthValue(*other.unit, 1)
			: -static_cast<double>(BattleHex::getDistance(self.unit->getPosition(), other.unit->getPosition()));
		if(value > score)
		{
			score = value;
			best = other.unit;
		}
	}
	return best;
}
}

RoundOutlook::RoundOutlook(const CPlayerBattleCallback & battle, const CStack & actor)
{
	double value[2] = {};
	double hitPoints[2] = {};
	for(const auto * unit : battle.battleAliveUnits())
	{
		if(unit->isGhost() || !unit->getPosition().isAvailable())
			continue;
		StackOutlook entry;
		entry.unit = unit;
		entry.mine = battle.battleMatchActionController(&actor, unit, true);
		entry.shoots = battle.battleCanShoot(unit);
		outlooks.push_back(entry);
		value[entry.mine] += armyValue(*unit);
		hitPoints[entry.mine] += static_cast<double>(unit->getAvailableHealth());
	}
	ownHitPointValue = value[true] / std::max(1.0, hitPoints[true]);
	enemyHitPointValue = value[false] / std::max(1.0, hitPoints[false]);

	double harm[2] = {};
	for(auto & self : outlooks)
	{
		self.prey = canAct(*self.unit) ? likelyPrey(battle, self, outlooks) : nullptr;
		if(!self.prey && self.shoots && canAct(*self.unit))
		{
			// Nobody stands in its Range yet: it has to walk like the others.
			self.shoots = false;
			self.prey = likelyPrey(battle, self, outlooks);
		}
		if(!self.prey)
			continue;
		self.distance = BattleHex::getDistance(self.unit->getPosition(), self.prey->getPosition());
		const int stride = std::max(1, static_cast<int>(self.unit->getMovementRange(0)));
		self.approach = self.shoots ? 0 : std::max(0, (self.distance - 2) / stride);
		const auto hit = battle.battleEstimateDamage(BattleAttackInfo(self.unit, self.prey, 0, self.shoots));
		self.outputHitPoints = std::min<double>(static_cast<double>(self.prey->getAvailableHealth()),
			std::midpoint(static_cast<double>(hit.damage.min), static_cast<double>(hit.damage.max))
				* horizonsBattleForecast::strikeCount(battle, *self.unit, self.shoots));
		self.output = healthValue(*self.prey, self.outputHitPoints);
		harm[self.mine] += self.output;
	}

	// Who is attacked is a guess: most of it falls on the likely prey, the rest on the whole side.
	constexpr double ON_PREY = 0.6;
	for(const auto & attacker : outlooks)
	{
		if(attacker.output <= 0 || attacker.approach > 1)
			continue;
		const double soon = attacker.approach == 0 ? 1.0 : 0.5;
		for(auto & victim : outlooks)
		{
			if(victim.mine == attacker.mine)
				continue;
			const double share = soon * ((victim.unit == attacker.prey ? ON_PREY : 0.0)
				+ (1.0 - ON_PREY) * armyValue(*victim.unit) / std::max(1.0, value[victim.mine]));
			const double hit = share * attacker.outputHitPoints;
			victim.incomingHitPoints += hit;
			victim.incoming += healthValue(*victim.unit, hit);
			if(attacker.shoots)
				victim.incomingShot += healthValue(*victim.unit, hit);
		}
	}
	for(auto & victim : outlooks)
	{
		const double most = armyValue(*victim.unit);
		if(victim.incoming > most && victim.incoming > 0)
		{
			victim.incomingShot *= most / victim.incoming;
			victim.incomingHitPoints = static_cast<double>(victim.unit->getAvailableHealth());
			victim.incoming = most;
		}
	}

	const double rounds = std::min(value[false] / std::max(1.0, harm[true]), value[true] / std::max(1.0, harm[false]));
	stay = std::clamp(rounds / (1.0 + rounds), 0.1, 0.85);
}

const StackOutlook * RoundOutlook::of(const battle::Unit * unit) const
{
	for(const auto & entry : outlooks)
		if(entry.unit == unit)
			return &entry;
	return nullptr;
}

double RoundOutlook::attacks(const StackOutlook & stack, int rounds) const
{
	if(!stack.prey)
		return 0;
	double total = stack.approach == 0 && stack.unit->willMove() ? 1.0 : 0.0;
	double later = stay;
	for(int round = 1; round < rounds; ++round, later *= stay)
		if(round >= stack.approach)
			total += later;
	return total;
}

double RoundOutlook::roundsUnderAttack(const StackOutlook & stack, int rounds) const
{
	// The share of this round's attackers that have not acted yet.
	double left = 0;
	double all = 0;
	for(const auto & attacker : outlooks)
		if(attacker.mine != stack.mine && attacker.output > 0)
		{
			all += attacker.output;
			if(attacker.unit->willMove())
				left += attacker.output;
		}
	double total = all > 0 ? left / all : 0.0;
	double later = stay;
	for(int round = 1; round < rounds; ++round, later *= stay)
		total += later;
	return total;
}
}
