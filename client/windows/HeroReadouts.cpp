/*
 * HeroReadouts.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroReadouts.h"
#include "CommandPresentation.h"

#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/HeroAttributeScale.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/entities/hero/PrimaryByLevel.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/nativeRules/CompiledLeadershipRules.h"
#include "../../lib/pathfinder/NewHorizonsMovement.h"
#include "../../lib/pathfinder/TurnInfo.h"
#include "../../lib/spells/NewHorizonsMagic.h"

#include <limits>

namespace heroReadouts
{
bool hasNewHorizonsView(const CGHeroInstance & hero)
{
	return hero.getPrimaryGrowthView().has_value() || hero.getArmyCommand().has_value()
		|| hero.getSiegeCapabilities().has_value()
		|| newHorizonsHeroes::usesPerkRules(hero.getPerkState().getRules());
}

bool showsLeadership(const CGHeroInstance * hero)
{
	return !hero || !hero->cb || leadershipModes::hasLeadership(hero->cb->getLeadershipMode());
}

Cell primary(const CGHeroInstance & hero, int skill, bool withGrowth)
{
	const auto attribute = static_cast<PrimarySkill>(skill);
	Cell result;
	result.value = std::to_string(hero.getPrimSkillLevel(attribute));
	const auto growth = hero.getPrimaryGrowthView();
	if(!growth)
	{
		result.help = GAME->translator().translate("core.arraytxt", 2 + skill);
		return result;
	}
	if(attribute == PrimarySkill::ATTACK || attribute == PrimarySkill::DEFENSE)
		result.help = "This attribute makes your Orders stronger. It is not added to the Attack or Defense of your creatures.";
	else if(attribute == PrimarySkill::SPELL_POWER)
		result.help = "Every point makes your spells stronger. The spellbook shows by how much for each spell. With 0 Spell Power only the fixed part of a spell works, and a spell with a duration lasts 1 round.";
	else
		result.help = "Every point gives " + std::to_string(heroAttributes::knowledgeMana(hero, 1)) + " maximum Mana, and "
			+ std::to_string(newHorizonsMagic::spellPointsRecoveryPerKnowledge(hero.getMagicRules()))
			+ " Mana recovered each day. With 0 Knowledge a hero has no Mana.";
	if(withGrowth)
	{
		const auto chance = std::to_string(growth->profile.growth[skill]) + "%";
		result.growth = chance;
		result.help += "\nEach new level gives one attribute point. The chance that it goes here is " + chance + ".";
		if(const auto * steps = newHorizonsHeroes::primaryByLevel(hero); steps && steps->perStep[skill] > 0)
			result.help += " The hero's specialty adds +" + std::to_string(steps->perStep[skill]) + " every "
				+ std::to_string(steps->levelStep) + " levels.";
	}
	return result;
}

Experience experience(const CGHeroInstance & hero)
{
	const auto curExp = hero.exp;
	const auto curLvlExp = LIBRARY->heroh->reqExp(hero.level);
	const auto nextLvlExp = LIBRARY->heroh->reqExp(hero.level + 1);
	const auto progress = curExp > curLvlExp ? curExp - curLvlExp : 0;
	const auto span = nextLvlExp > curLvlExp ? nextLvlExp - curLvlExp : 1;
	Experience result;
	result.value = std::to_string(progress) + " / " + std::to_string(span);
	result.progress = static_cast<double>(progress) / static_cast<double>(span);
	result.help = "Experience: " + std::to_string(hero.exp)
		+ "\nCurrent level progress: " + std::to_string(progress) + " / " + std::to_string(span)
		+ "\nNext level requires " + std::to_string(nextLvlExp) + " total experience ("
		+ std::to_string(nextLvlExp > hero.exp ? nextLvlExp - hero.exp : 0) + " needed).";
	return result;
}

Cell leadership(const CGHeroInstance & hero)
{
	Cell result;
	result.help = commandPresentation::commandHelp(hero);
	if(newHorizonsHeroes::usesLeadershipEfficiency(hero.getCapabilityRules()))
	{
		const auto readout = newHorizonsHeroes::leadershipHeroReadout(hero);
		result.value = std::to_string(readout.effectiveLeadership);
		if(const auto * rules = hero.compiledLeadership();
			rules && hero.level < static_cast<uint32_t>(std::numeric_limits<int>::max()))
		{
			const int level = static_cast<int>(hero.level);
			// The Authority rank applies to the next level too, so the gain is what the shown value will rise by.
			const auto growth = newHorizonsHeroes::leadershipWithBonusPercent(readout.baseLeadership
				+ rules->rating(level + 1) - rules->rating(level), readout.authorityBonusPercent) - readout.effectiveLeadership;
			result.growth = "+" + std::to_string(growth);
			result.help += "\nNext level grants +" + std::to_string(growth) + " Leadership.";
		}
		return result;
	}
	if(const auto capacity = hero.getLeadershipCapacity())
	{
		result.value = std::to_string(capacity->capacity);
		return result;
	}
	if(hero.getHeroClass() && GAME && GAME->interface() && GAME->interface()->cb)
	{
		const auto & worldRules = GAME->interface()->cb->getHeroCapabilityRules();
		if(newHorizonsHeroes::usesRules(worldRules))
		{
			const auto resolved = newHorizonsHeroes::resolveCapabilityRules(worldRules, hero.getHeroClass()->getId());
			if(newHorizonsHeroes::usesRules(resolved) && resolved.Struct().contains("profile"))
			{
				const int rating = newHorizonsHeroes::capabilityLeadershipRating(resolved, hero.level);
				result.value = std::to_string(newHorizonsCommand::effectiveLeadership(hero, rating));
				return result;
			}
		}
	}
	const auto command = hero.getArmyCommand();
	result.value = command ? std::to_string(command->effective()) : "--";
	return result;
}

Cell manaRegeneration(const CGHeroInstance & hero)
{
	const auto regain = hero.manaRegain();
	Cell result;
	result.value = "+" + std::to_string(regain) + " / day";
	result.help = "Mana Regeneration: +" + std::to_string(regain)
		+ " per day.\nPoints of mana naturally recovered at the start of each day.";
	return result;
}

namespace
{
std::string signedValue(std::int64_t value)
{
	return value > 0 ? "+" + std::to_string(value) : std::to_string(value);
}

std::string limitBreakdown(const char * label, const newHorizonsMovement::DailyMovementBreakdown & breakdown)
{
	std::string text = "\n" + std::string(label) + " maximum: " + std::to_string(breakdown.limit)
		+ ". Inputs in order (including Logistics and other active bonuses): 200 base; base adjustment " + signedValue(breakdown.baseAdjustment)
		+ "; " + signedValue(breakdown.percentageToBase) + "% to base; flat " + signedValue(breakdown.flat)
		+ " (including " + signedValue(breakdown.levelGrowth) + " from hero levels)"
		+ "; " + signedValue(breakdown.percentageToAll) + "% to all.";
	if(breakdown.lowerBound)
		text += " Minimum bound: " + std::to_string(*breakdown.lowerBound) + ".";
	if(breakdown.upperBound)
		text += " Maximum bound: " + std::to_string(*breakdown.upperBound) + ".";
	return text;
}

std::string movementRulesText(const CGHeroInstance & hero)
{
	const auto landMovement = newHorizonsMovement::currentDailyMovementBreakdown(&hero, false);
	const auto seaMovement = newHorizonsMovement::currentDailyMovementBreakdown(&hero, true);
	if(!landMovement || !seaMovement)
		return {};
	std::string text = limitBreakdown("Land", *landMovement) + limitBreakdown("Sea", *seaMovement);
	if(hero.hasActivePerk("new-horizons:logistics", "new-horizons:logistics.navigation"))
		text += "\nSea includes Navigation's +25% in its percent-to-base total.";

	const auto turnInfo = hero.getTurnInfo(0);
	text += "\nSteps: 10 orthogonal / 14 diagonal; final tile cost rounds up after modifiers.";
	text += "\nTerrain: x1.40 non-native, x1.80 Desert, x1.00 native. Native means the hero or entire army qualifies; one native stack alone does not suffice.";
	if(turnInfo->hasNewHorizonsPathfinding())
		text += " Active Pathfinding halves only the terrain surcharge.";
	if(turnInfo->hasNewHorizonsWayfarer())
		text += " Active Wayfarer caps the terrain multiplier at x1.25 after Pathfinding.";
	text += "\nRoad: x0.67.";
	if(turnInfo->hasNewHorizonsRoadmaster())
		text += " Active Roadmaster further multiplies road cost by x0.75.";
	text += "\nSpecial travel: Water Walk/Fly steps use x1.50. Creature Speed is not a Movement modifier.";
	return text;
}
}

Movement movement(const CGHeroInstance & hero)
{
	const auto growth = newHorizonsMovement::levelMovementBonus(hero.getPrimaryGrowthRules(), 2);
	const bool embarked = hero.inBoat();
	const auto points = std::to_string(hero.movementPointsRemaining()) + " / " + std::to_string(hero.movementPointsLimit());
	Movement result;
	result.growth = growth > 0 ? "+" + std::to_string(growth) : "";
	result.icon = embarked ? "NH_perk_navigation" : "NH_hero_movement_44";
	result.label = embarked ? "Sea Movement" : "Movement";
	result.value = points;
	result.help = (embarked ? "Sea Movement points remaining / current limit: " : "Movement points remaining / current limit: ")
		+ points + "." + movementRulesText(hero);
	return result;
}

Cell vision(const CGHeroInstance & hero)
{
	const auto sight = hero.getSightRadius();
	Cell result;
	result.value = std::to_string(sight);
	result.help = "Vision radius: " + std::to_string(sight)
		+ " tiles.\nScouting distance for clearing fog of war and discovering adventure map objects."
		+ "\nAn item that improves vision counts from the next day.";
	return result;
}
}
