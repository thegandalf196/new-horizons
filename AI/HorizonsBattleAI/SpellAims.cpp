/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellAims.h"
#include "HeroActions.h"
#include "RoundOutlook.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CObstacleInstance.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsSoulChain.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/battle/AccessibilityInfo.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsPurify.h"
#include "../../lib/spells/NewHorizonsRealityWarp.h"
#include "../../lib/spells/NewHorizonsVengefulVines.h"

namespace horizonsCombat
{
namespace
{
using battle::Destination;
using battle::Target;

struct AimQuestion
{
	const CPlayerBattleCallback & battle;
	const RoundOutlook & outlook;
	const CGHeroInstance & hero;
	const spells::Mechanics & mechanics;
	/// How many hexes a trap spell asks for.
	size_t count;
};

/// The stacks of one side, the most valuable by the given measure first.
template<typename Rank>
std::vector<const StackOutlook *> ranked(const RoundOutlook & outlook, bool mine, const Rank & rank)
{
	std::vector<const StackOutlook *> result;
	for(const auto & stack : outlook.stacks())
		if(stack.mine == mine)
			result.push_back(&stack);
	std::ranges::stable_sort(result, std::ranges::greater{}, [&](const auto * stack) { return rank(*stack); });
	return result;
}

double hitPointWorth(const StackOutlook & stack)
{
	return healthValue(*stack.unit, 1);
}

std::vector<Target> eachStack(const AimQuestion & question)
{
	std::vector<Target> result;
	for(const auto & stack : question.outlook.stacks())
		result.push_back({Destination(stack.unit)});
	return result;
}

/// The drained enemy and the friend that needs its blood most.
std::vector<Target> drainPairs(const AimQuestion & question)
{
	std::vector<Target> result;
	const auto friends = ranked(question.outlook, true, [](const StackOutlook & stack)
	{
		return healthValue(*stack.unit, static_cast<double>(stack.unit->getSurvivingMissingHealth()));
	});
	if(friends.empty())
		return result;
	for(const auto & stack : question.outlook.stacks())
		if(!stack.mine)
			result.push_back({Destination(stack.unit), Destination(friends.front()->unit)});
	return result;
}

/// One to five blades, always for the enemies whose hit points are dearest.
std::vector<Target> daggerFans(const AimQuestion & question)
{
	std::vector<Target> result;
	Target chosen;
	for(const auto * enemy : ranked(question.outlook, false, hitPointWorth))
	{
		if(chosen.size() == 5)
			break;
		chosen.emplace_back(enemy->unit);
		// An immune stack must not spoil the fans that would include it.
		if(!question.mechanics.canBeCastAt({Destination(enemy->unit)}))
		{
			chosen.pop_back();
			continue;
		}
		result.push_back(chosen);
	}
	return result;
}

/// Each enemy as the victim, linked to the stacks most likely to be hit.
std::vector<Target> soulChains(const AimQuestion & question)
{
	std::vector<Target> result;
	const auto most = static_cast<size_t>(newHorizonsSoulChain::maximumTargets(question.battle, question.battle.battleGetMySide()));
	auto linked = ranked(question.outlook, false, [](const StackOutlook & stack) { return stack.incomingHitPoints; });
	std::erase_if(linked, [&](const auto * stack) { return !question.mechanics.canBeCastAt({Destination(stack->unit)}); });
	for(const auto * primary : linked)
	{
		Target chain{Destination(primary->unit)};
		for(const auto * other : linked)
			if(other != primary && chain.size() < most)
				chain.emplace_back(other->unit);
		if(chain.size() > 1)
			result.push_back(std::move(chain));
	}
	return result;
}

bool carriesMagic(const battle::Unit & unit)
{
	static const auto magic = Selector::sourceType()(BonusSource::SPELL_EFFECT);
	return unit.hasBonus(magic);
}

std::vector<Target> warpPairs(const AimQuestion & question)
{
	std::vector<Target> result;
	for(const auto & own : question.outlook.stacks())
		for(const auto & hostile : question.outlook.stacks())
		{
			if(!own.mine || hostile.mine || (!carriesMagic(*own.unit) && !carriesMagic(*hostile.unit)))
				continue;
			const auto prepared = newHorizonsRealityWarp::prepareExchange(question.battle, own.unit->unitId(), hostile.unit->unitId());
			if(prepared.exchange && std::ranges::any_of(prepared.previews,
				[](const auto & preview) { return preview.reason == newHorizonsRealityWarp::StayReason::MOVED; }))
				result.push_back({Destination(own.unit), Destination(hostile.unit)});
		}
	return result;
}

/// Three connected hexes, one selection for every different group of enemies they can touch.
std::vector<Target> vineTriples(const AimQuestion & question)
{
	std::map<int, uint32_t> enemyAt;
	uint32_t bit = 1;
	for(const auto & stack : question.outlook.stacks())
		if(!stack.mine)
		{
			for(const auto hex : stack.unit->getHexes())
				enemyAt[hex.toInt()] = bit;
			bit <<= 1;
		}
	std::set<uint32_t> covered{0};
	std::vector<Target> result;
	for(const auto & triple : newHorizonsVengefulVines::connectedTriples())
	{
		uint32_t group = 0;
		for(const auto hex : triple)
			if(const auto found = enemyAt.find(hex.toInt()); found != enemyAt.end())
				group |= found->second;
		if(!covered.insert(group).second)
			continue;
		Target aim;
		for(const auto hex : triple)
			aim.emplace_back(hex);
		result.push_back(std::move(aim));
	}
	return result;
}

std::vector<Target> ownPositions(const AimQuestion & question)
{
	std::vector<Target> result;
	for(const auto & stack : question.outlook.stacks())
		if(stack.mine && !purifyChoices(question.battle, question.hero, stack.unit->getPosition()).empty())
			result.push_back({Destination(stack.unit->getPosition())});
	return result;
}

std::vector<Target> sceneryHexes(const AimQuestion & question)
{
	std::vector<Target> result;
	for(const auto & obstacle : question.battle.battleGetAllObstacles())
		if(obstacle && obstacle->obstacleType == CObstacleInstance::USUAL)
			if(const auto tiles = obstacle->getAffectedTiles(); !tiles.empty())
				result.push_back({Destination(tiles.front())});
	return result;
}

/// The hexes next to the prey of each stack that would otherwise have to walk.
std::vector<Target> leaps(const AimQuestion & question)
{
	std::vector<Target> result;
	for(const auto & stack : question.outlook.stacks())
		if(stack.mine && !stack.shoots && stack.prey && stack.approach > 0 && stack.unit->willMove())
			for(const auto hex : stack.prey->getSurroundingHexes())
			{
				Target leap{Destination(stack.unit), Destination(hex)};
				if(!hex.isAvailable() || !question.mechanics.canBeCastAt(leap))
					continue;
				result.push_back(std::move(leap));
				break;
			}
	return result;
}

/// The free hex nearest to an enemy: whoever appears there fights soonest and blocks the way.
std::vector<Target> frontHex(const AimQuestion & question)
{
	std::vector<std::pair<int, int>> places;
	std::set<int> seen;
	for(const auto & stack : question.outlook.stacks())
		for(const auto hex : stack.unit->getSurroundingHexes())
		{
			if(!hex.isAvailable() || !seen.insert(hex.toInt()).second || question.battle.battleGetUnitByPos(hex, true))
				continue;
			int nearest = GameConstants::BFIELD_WIDTH;
			for(const auto & enemy : question.outlook.stacks())
				if(!enemy.mine)
					nearest = std::min(nearest, static_cast<int>(BattleHex::getDistance(hex, enemy.unit->getPosition())));
			places.emplace_back(nearest, hex.toInt());
		}
	std::ranges::sort(places);
	for(const auto & [distance, hex] : places)
	{
		Target place{Destination(BattleHex(hex))};
		if(question.mechanics.canBeCastAt(place))
			return {std::move(place)};
	}
	return {};
}

/// As many concealed traps as the spell lays, in the way of the enemies on foot.
std::vector<Target> trapFields(const AimQuestion & question)
{
	Target field;
	for(const auto & trap : trapHexes(question.battle, question.outlook))
		if(field.size() < question.count)
			field.emplace_back(trap.hex);
	return field.empty() || field.size() < question.count ? std::vector<Target>{} : std::vector<Target>{std::move(field)};
}

/// Three hexes in a row that start in the way of an enemy.
std::vector<Target> fireLines(const AimQuestion & question)
{
	std::vector<Target> result;
	std::set<const StackOutlook *> met;
	for(const auto & trap : trapHexes(question.battle, question.outlook))
	{
		if(!met.insert(trap.walker).second)
			continue;
		for(const auto direction : BattleHex::hexagonalDirections())
		{
			Target line{Destination(trap.hex)};
			while(line.size() < 3 && line.back().hexValue.isAvailable())
				line.emplace_back(line.back().hexValue.cloneInDirection(direction, false));
			if(line.back().hexValue.isAvailable())
				result.push_back(std::move(line));
		}
	}
	return result;
}

struct AimShape
{
	std::string_view spell;
	std::vector<Target> (*aims)(const AimQuestion &);
};

/// Spells that take more than one creature. All others aim at each stack in turn.
constexpr std::array SHAPES{
	AimShape{"new-horizons:lifeDrain", drainPairs},
	AimShape{"new-horizons:stormOfDaggers", daggerFans},
	AimShape{"new-horizons:soulChain", soulChains},
	AimShape{"new-horizons:realityWarp", warpPairs},
	AimShape{"new-horizons:vengefulVines", vineTriples},
	AimShape{"new-horizons:purify", ownPositions},
	AimShape{"new-horizons:transfigureMatter", sceneryHexes},
	AimShape{"core:teleport", leaps},
	AimShape{"core:landMine", trapFields},
	AimShape{"core:quicksand", trapFields},
	AimShape{"core:fireWall", fireLines},
	AimShape{"new-horizons:summonTrolls", frontHex},
	AimShape{"new-horizons:summonLivingArmor", frontHex},
	AimShape{"new-horizons:elementalConvergence", frontHex},
};
}

std::vector<TrapHex> trapHexes(const CPlayerBattleCallback & battle, const RoundOutlook & outlook)
{
	// No spell places more than this many traps.
	constexpr size_t MOST = 8;
	std::vector<const StackOutlook *> walkers = ranked(outlook, false, [](const StackOutlook & stack) { return stack.output; });
	std::erase_if(walkers, [](const auto * stack)
	{
		return !stack->prey || stack->shoots || stack->distance <= 1 || stack->unit->hasBonusOfType(BonusType::FLYING);
	});
	const auto accessibility = battle.getAccessibility();
	std::vector<TrapHex> result;
	std::set<int> taken;
	for(bool found = true; found && result.size() < MOST;)
	{
		found = false;
		for(const auto * walker : walkers)
		{
			const auto goal = walker->prey->getPosition();
			BattleHex best = BattleHex::INVALID;
			for(const auto hex : walker->unit->getSurroundingHexes())
				if(hex.isAvailable() && !taken.contains(hex.toInt()) && newHorizonsMagic::placedSpellHexIsLegal(battle, accessibility, hex, battle.battleGetMySide())
					&& (!best.isAvailable() || BattleHex::getDistance(hex, goal) < BattleHex::getDistance(best, goal)))
					best = hex;
			if(!best.isAvailable())
				continue;
			taken.insert(best.toInt());
			result.push_back({best, walker});
			found = true;
		}
	}
	return result;
}

std::vector<Target> spellAims(const CPlayerBattleCallback & battle, const RoundOutlook & outlook,
	const CGHeroInstance & hero, const CSpell & spell, const spells::Mechanics & mechanics, double shown)
{
	const auto key = spell.getJsonKey();
	const AimQuestion question{battle, outlook, hero, mechanics, spell.getId() == SpellID(SpellID::LAND_MINE)
		? static_cast<size_t>(std::max(1, mechanics.getNewHorizonsLandMinePatchCount())) : static_cast<size_t>(std::max(1.0, shown))};
	if(const auto found = std::ranges::find(SHAPES, std::string_view(key), &AimShape::spell); found != SHAPES.end())
		return found->aims(question);
	const auto types = mechanics.getTargetTypes();
	if(types.size() == 1 && types.front() == spells::AimType::NOTHING)
		return {Target{Destination(BattleHex::INVALID)}};
	if(types.size() == 1 && types.front() == spells::AimType::CREATURE)
		return eachStack(question);
	return {};
}

std::vector<std::pair<int32_t, SpellID>> purifyChoices(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, BattleHex centre)
{
	std::vector<std::pair<int32_t, SpellID>> result;
	const auto side = battle.battleGetMySide();
	for(const auto & stack : newHorizonsPurify::eligibleStacks(battle, side, centre,
		std::max(0, hero.getEffectPower(newHorizonsPurify::spellID().toSpell())), newHorizonsPurify::hasPurifierPerk(&hero)))
	{
		const auto * unit = battle.battleGetUnitByID(static_cast<uint32_t>(stack.unitId));
		int left = stack.maximumSpellEffectChoices;
		if(stack.physicalPoison && !stack.physicalPoisonAutomaticallyCleared && left > 0)
		{
			result.emplace_back(stack.unitId, newHorizonsPurify::physicalPoisonChoiceID());
			--left;
		}
		for(const auto source : stack.spellEffectGroups)
		{
			// Lifting the magic that holds a hostile stack on this side would give it back.
			if(left <= 0 || !unit || newHorizonsPurify::removalReturnsHostileStack(*unit, side, source))
				continue;
			result.emplace_back(stack.unitId, source);
			--left;
		}
	}
	return result;
}
}
