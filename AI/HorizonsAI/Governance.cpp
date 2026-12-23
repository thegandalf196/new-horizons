/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Governance.h"
#include "RewardRows.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/Calendar.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorLandUse.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/spells/CSpell.h"
#include <map>
#include <sstream>

namespace horizons
{
namespace
{
/// The row in the settings for a project whose quote does not say all it gives.
const char * effectName(newHorizonsGovernors::ProjectType type)
{
	using newHorizonsGovernors::ProjectType;
	switch(type)
	{
		case ProjectType::FORTIFICATIONS: return "fortifications";
		case ProjectType::MINE_GUARDS: return "mineGuards";
		case ProjectType::CISTERNS: return "cisterns";
		case ProjectType::MYSTIC_POND: return "mysticPond";
		case ProjectType::ARCANE_RESERVOIR: return "arcaneReservoir";
		case ProjectType::PUBLIC_WORKS: return "publicWorks";
		case ProjectType::COMMODITY_EXCHANGE: return "commodityExchange";
		case ProjectType::OSSUARY_RITES: return "ossuaryRites";
		case ProjectType::ARMORY_DRILLS: return "armoryDrills";
		case ProjectType::POST_HORSES: return "postHorses";
		case ProjectType::ROYAL_STABLES: return "royalStables";
		case ProjectType::FOUNTAIN_PILGRIMAGE: return "fountainPilgrimage";
		case ProjectType::FIRE_ADEPTS: return "fireAdepts";
		case ProjectType::INFERNAL_PACT: return "infernalPact";
		case ProjectType::AMPLIFIER_ATTUNEMENT: return "amplifierAttunement";
		case ProjectType::WAR_SEMINARS: return "warSeminars";
		case ProjectType::BALLISTA_CREWS: return "ballistaCrews";
		case ProjectType::BLOOD_RITES: return "bloodRites";
		default: return "";
	}
}
}

std::optional<int> administerGovernors(CCallback & callback)
{
	using namespace newHorizonsGovernors;
	if(!enabled(callback) && !projectsEnabled(callback))
		return {};
	const auto & administration = callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["aiAdministration"];
	if(!administration.isNull() && !administration.Bool())
		return {};

	auto towns = callback.getTownsInfo();
	std::ranges::sort(towns, {}, &CGTownInstance::id);
	auto heroes = callback.getHeroesInfo();
	std::ranges::sort(heroes, {}, &CGHeroInstance::id);
	const auto fieldCommander = std::ranges::max_element(heroes, {}, &CGHeroInstance::getTotalStrength);
	for(const auto * town : towns)
	{
		if(newHorizonsEstates::townSteward(*town))
			continue;
		for(const auto * hero : {town->getGarrisonHero(), town->getVisitingHero()})
		{
			if(!hero || fieldCommander == heroes.end() || hero == *fieldCommander
				|| newHorizonsEstates::stewardedTown(*hero) || !canAppoint(*town, *hero))
				continue;
			const int request = callback.assignTownSteward(town->id, hero->id);
			if(request >= 0)
				return request;
		}
	}
	if(!projectsEnabled(callback))
		return {};

	struct Investment
	{
		ObjectInstanceID town, target;
		ProjectType type;
		SpellID spell;
		int64_t surplus;
		std::vector<int3> tiles;
	};
	const auto & settings = adventureSettings();
	std::optional<Investment> best;
	std::map<std::pair<ObjectInstanceID,ProjectType>,std::pair<int64_t,int64_t>> weighed; ///< each type's best return and surplus, for the log
	const auto week = callback.getCalendar().getDaysInWeek();
	auto holdings = callback.getMyObjects();
	std::ranges::sort(holdings, {}, &CGObjectInstance::id);
	const auto visible = callback.getAllVisitableObjs();
	for(const auto * town : towns)
	{
		if(!callback.getGovernorProject(town->id).empty() || !canWorkOnProject(*town))
			continue;
		const bool threatened = std::ranges::any_of(visible, [&](const CGObjectInstance * object)
		{
			return object->ID == Obj::HERO && object->getOwner().isValidPlayer()
				&& callback.getPlayerRelations(town->getOwner(), object->getOwner()) == PlayerRelations::ENEMIES
				&& object->visitablePos().z == town->visitablePos().z
				&& object->visitablePos().dist2d(town->visitablePos()) < 8;
		});
		const auto consider = [&](ProjectType type, ObjectInstanceID target, SpellID spell = SpellID::NONE,
			const std::vector<int3> & tiles = std::vector<int3>{})
		{
			const auto quote = projectQuote(*town, type, target, spell, tiles);
			if(!quote || !callback.getResourceAmount().canAfford(quote->cost))
				return;
			const auto work = workPerDawn(*town, type, spell);
			if(work <= 0)
				return;
			const int64_t days = (threatened ? 1 : 6) * week - (quote->requiredWork + work - 1) / work;
			if(days <= 0)
				return;
			int64_t value = days * quote->dailyIncomeIncrease.marketValue();
			for(const auto & [creature, increase] : quote->weeklyGrowthIncrease)
				value += days * increase * creature.toCreature()->getFullRecruitCost().marketValue() / week;
			// Estimate one construction per week which can consume the quoted discount.
			ResourceSet saved;
			saved[GameResID::WOOD] = quote->constructionWoodDiscountIncrease;
			saved[GameResID::ORE] = quote->constructionOreDiscountIncrease;
			value += days * saved.marketValue() / week;
			if(spell.hasValue())
				for(const auto * hero : heroes)
					if(hero->canLearnSpell(spell.toSpell()))
						value += static_cast<int64_t>(settings.visits.spellLevel * callback.getSpellLevel(spell) * (hero == *fieldCommander ? 1 : settings.escortExperience));
			if(const auto effect = settings.projects.find(effectName(type)); effect != settings.projects.end())
				value += static_cast<int64_t>(static_cast<double>(days) * effect->second / static_cast<double>(week));
			const auto surplus = value - quote->cost.marketValue();
			auto & line = weighed.try_emplace({town->id, type}, std::pair{value, surplus}).first->second;
			if(surplus > line.second)
				line = {value, surplus};
			if(surplus > 0 && (!best || surplus > best->surplus))
				best = Investment{town->id, target, type, spell, surplus, tiles};
		};
		for(const auto * holding : holdings)
		{
			if(callback.getGovernorJurisdictionObject(holding->id) != town->id)
				continue;
			if(dynamic_cast<const CGMine *>(holding))
				consider(ProjectType::MINE, holding->id);
			else if(dynamic_cast<const CGDwelling *>(holding) && !dynamic_cast<const CGTownInstance *>(holding))
				consider(ProjectType::DWELLING, holding->id);
		}
		// Let the rules for this town and saved match determine availability. Only
		// effects with a priced field in the quote can contribute to the estimate.
		for(int index = static_cast<int>(ProjectType::PASTURES); index <= static_cast<int>(ProjectType::LAST); ++index)
		{
			const auto type = static_cast<ProjectType>(index);
			if(landProjectType(type))
			{
				auto tiles = eligibleGovernorLandTiles(*town, type);
				const auto limit = std::max(0, maximumLandOrderTiles(*town, type));
				tiles.resize(std::min(tiles.size(), static_cast<size_t>(limit)));
				std::ranges::sort(tiles);
				if(!tiles.empty())
					consider(type, town->id, SpellID::NONE, tiles);
			}
			else if(!spellProjectType(type))
				consider(type, town->id);
		}
		for(const auto spell : candidates(*town))
		{
			consider(ProjectType::SPELL_RESEARCH, town->id, spell);
			consider(ProjectType::SCRIPTORIUM, town->id, spell);
		}
	}
	if(best)
	{
		const int request = callback.commissionGovernorProject(best->town, best->type, best->target, best->spell, best->tiles);
		std::ostringstream others;
		for(const auto & [key, worth] : weighed)
			if(key.first == best->town)
				others << ' ' << static_cast<int>(key.second) << ':' << worth.first << '/' << worth.second;
		logAi->debug("HorizonsAI project town %d takes %d, surplus %lld, of type:return/surplus%s", best->town.getNum(), static_cast<int>(best->type),
			static_cast<long long>(best->surplus), others.str());
		if(request >= 0)
			return request;
	}
	return {};
}
}
