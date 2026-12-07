/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsLeadership.h"
#include "../creature/NewHorizonsCreatureCategoryRules.h"
#include "../../CCreatureHandler.h"
#include "../../mapObjects/CGHeroInstance.h"
#include <set>

namespace newHorizonsHeroes
{
LeadershipComposition captureLeadershipComposition(const CGHeroInstance & hero,
	const CCreatureSet * armyContext)
{
	const auto * army = armyContext ? armyContext : hero.getArmy();
	std::vector<CreatureID> creatures;
	if(army)
		for(const auto & [slot, stack] : army->Slots())
			if(stack && stack->getCount() > 0)
				creatures.push_back(stack->getCreatureID());
	return captureLeadershipComposition(hero, creatures);
}

LeadershipComposition captureLeadershipComposition(const CGHeroInstance & hero,
	std::span<const CreatureID> stacks)
{
	const auto & rules = hero.getCapabilityRules();
	if(!usesLeadershipEfficiency(rules)) return {};
	LeadershipComposition result;
	result.captured = true;
	std::set<std::string> lines;
	bool repeated = false, core = false, elite = false, champion = false;
	const auto & capturedLines = rules["leadership"]["resolvedCreatureLines"].Struct();
	for(const auto creatureID : stacks)
	{
		if(!creatureID.hasValue()) continue;
		const auto * creature = creatureID.toCreature();
		if(!creature) continue;
		const auto found = capturedLines.find(creature->getJsonKey());
		const auto line = found != capturedLines.end() ? found->second.String() : creature->getJsonKey();
		repeated |= !lines.insert(line).second;
		const auto traits = hero.getCommandCreatureTraits(creatureID);
		if(!traits.category) continue;
		core |= *traits.category == newHorizonsCreatures::CreatureCategory::CORE;
		elite |= *traits.category == newHorizonsCreatures::CreatureCategory::ELITE;
		champion |= *traits.category == newHorizonsCreatures::CreatureCategory::CHAMPION;
	}
	result.regimentalOrganization = !repeated && lines.size() >= 3;
	result.combinedArms = core && elite && champion;
	return result;
}
}
