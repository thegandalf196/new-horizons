/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCapabilityText.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace heroCapabilityText
{
std::string siege(const CGHeroInstance & hero, const std::optional<newHorizonsHeroes::SiegeCapabilities> & capabilities)
{
	const bool supply = newHorizonsQuartermaster::usesSupply(&hero);
	std::string result = supply
		? "Siege rating used by Ballista, Catapult and defensive tower formulas. It is not spent.\n"
		: "Siege rating used by Ballista, Catapult, First Aid Tent and defensive tower formulas. It is not spent.\n";
	if(!capabilities)
		return result + "No saved siege capability rules for this hero.";
	if(hero.getCapabilityRules()["rulesetVersion"].Integer() >= 3)
		return result + "War Machines rank: " + std::to_string(capabilities->warMachinesRank)
			+ ". Open Hero development for saved damage/control details.";
	return result + "Skill ranks: Artillery " + std::to_string(capabilities->artilleryRank) + ", Ballistics "
		+ std::to_string(capabilities->ballisticsRank) + ", First Aid " + std::to_string(capabilities->firstAidRank)
		+ ". Open Hero development for saved damage/control details.";
}

std::string supply(const CGHeroInstance & hero, const std::optional<newHorizonsHeroes::SiegeCapabilities> & capabilities)
{
	std::string result = "Supply rating used by First Aid Tent and Ammo Cart formulas. It is not spent.\n";
	if(!capabilities)
		return result + "No saved capability rules for this hero.";
	if(!newHorizonsQuartermaster::usesSupply(&hero))
		return result + "This game's rules scale the Tent and Cart with Siege, so Supply equals Siege here.";
	return result + "Quartermaster rank: " + std::to_string(capabilities->quartermasterRank)
		+ ". Basic Quartermaster grants direct control of the First Aid Tent.";
}
}
