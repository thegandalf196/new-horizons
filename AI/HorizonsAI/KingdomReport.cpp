/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "KingdomReport.h"
#include "GuardForecast.h"
#include "RewardRows.h"
#include "Strategy.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/ResourceSet.h"
#include <sstream>

namespace horizons
{
namespace
{
int exploredPercent(CCallback & cb)
{
	const auto size = cb.getMapSize();
	int64_t seen = 0;
	for(int z = 0; z < size.z; ++z)
		for(int x = 0; x < size.x; ++x)
			for(int y = 0; y < size.y; ++y)
				seen += cb.isVisible(int3(x, y, z)) ? 1 : 0;
	const int64_t total = static_cast<int64_t>(size.x) * size.y * size.z;
	return static_cast<int>(100 * seen / std::max<int64_t>(1, total));
}

std::string armyText(const CArmedInstance & army, const CGHeroInstance * commander)
{
	std::ostringstream out;
	const bool capped = commander && newHorizonsHeroes::hardLeadership::active(*commander);
	const auto slots = newHorizonsHeroes::hardLeadership::slotsOf(army);
	for(const auto & [slot, stack] : army.Slots())
	{
		out << ' ' << stack->getCount() << 'x' << stack->getCreatureID().toCreature()->getJsonKey();
		if(capped)
			out << "/max" << newHorizonsHeroes::hardLeadership::maximum(*commander, stack->getCreatureID(), slots);
	}
	return out.str();
}

void reportTown(CCallback & cb, const CGTownInstance & town, const char * moment)
{
	std::ostringstream stock;
	for(size_t row = 0; row < town.creatures.size(); ++row)
		if(town.creatures[row].first && !town.creatures[row].second.empty())
			stock << ' ' << town.creatures[row].first << 'x'
				<< town.creatures[row].second.back().toCreature()->getJsonKey();
	std::ostringstream open;
	for(const auto & [id, building] : town.getTown()->buildings)
	{
		if(building->mode != CBuilding::BUILD_NORMAL || town.hasBuilt(id))
			continue;
		const auto state = cb.canBuildStructure(&town, id);
		if(state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES
			|| state == EBuildingState::CANT_BUILD_TODAY)
			open << ' ' << id.getNum() << ':' << static_cast<int>(state) << ':' << town.getBuildingCost(id).toString();
	}
	const auto * visitor = town.getVisitingHero();
	const auto * resident = town.getGarrisonHero();
	logAi->trace("HorizonsAI kingdom %s town %d %s hall %d fort %d built %d income %d visitor %d resident %d garrison%s | unrecruited%s | buildable (id:state:cost)%s",
		moment, town.id.getNum(), town.getFaction()->getJsonKey(), town.hallLevel(), static_cast<int>(town.fortLevel()),
		static_cast<int>(town.getBuildings().size()), static_cast<int>(town.dailyIncome()[EGameResID::GOLD]),
		visitor ? visitor->id.getNum() : -1, resident ? resident->id.getNum() : -1,
		armyText(*town.getUpperArmy(), nullptr), stock.str(), open.str());
}

/// Object types in sight that no hero of the player visited and the reward rows do not price: what
/// the planner cannot want. Once a week.
void reportUnpriced(CCallback & cb)
{
	std::map<std::string,int> types;
	for(const auto * object : cb.getAllVisitableObjs())
		if(!object->getOwner().isValidPlayer() && !adventureSettings().rewards.contains(object->ID) && !object->wasVisited(*cb.getPlayerID()))
			++types[object->getTypeName() + '.' + object->getSubtypeName()];
	std::ostringstream out;
	for(const auto & [type, count] : types)
		out << ' ' << type << ':' << count;
	logAi->debug("HorizonsAI kingdom end unpriced player %s day %d%s", cb.getPlayerID()->toString(), cb.getCalendar().getCurrentDay(), out.str());
}

/// The kinds of artifacts that a hero has, those that are worn first.
void reportItems(const CGHeroInstance & hero, const char * moment)
{
	std::ostringstream items;
	for(const auto & [slot, info] : hero.artifactsWorn)
		if(!info.locked && info.getArt() && !info.getArt()->getType()->isBig())
			items << ' ' << info.getArt()->getTypeId().getNum();
	items << " backpack";
	for(const auto & info : hero.artifactsInBackpack)
		if(info.getArt())
			items << ' ' << info.getArt()->getTypeId().getNum();
	logAi->trace("HorizonsAI kingdom %s items of hero %d worn%s", moment, hero.id.getNum(), items.str());
}

void reportHero(const CGHeroInstance & hero, const char * moment)
{
	const auto * home = newHorizonsEstates::stewardedTown(hero);
	int skills = 0;
	int ranks = 0;
	for(const auto & [skill, rank] : hero.secSkills)
		if(skill.hasValue())
		{
			++skills;
			ranks += rank;
		}
	logAi->trace("HorizonsAI kingdom %s hero %d level %d at %s movement %d/%d mana %d/%d army %llu power %.2f garrisoned %d governs %d leadership %lld skills %d ranks %d troops%s",
		moment, hero.id.getNum(), hero.level, hero.visitablePos().toString(), hero.movementPointsRemaining(),
		hero.movementPointsLimit(), static_cast<int>(hero.getManaAvailable()), hero.manaLimit(), static_cast<unsigned long long>(hero.getArmyStrength()),
		hero.getHeroStrength(), hero.isGarrisoned() ? 1 : 0, home ? home->id.getNum() : -1,
		static_cast<long long>(newHorizonsHeroes::leadershipHeroReadout(hero).effectiveLeadership), skills, ranks, armyText(hero, &hero));
	if(!hero.artifactsWorn.empty() || !hero.artifactsInBackpack.empty())
		reportItems(hero, moment);
}
}

void reportKingdom(CCallback & cb, const char * moment)
{
	if(!logAi->isDebugEnabled())
		return;
	if(cb.getCalendar().getCurrentDay() % 7 == 0 && std::string_view(moment) == "end")
		reportUnpriced(cb);
	const auto heroes = cb.getHeroesInfo();
	const auto towns = cb.getTownsInfo();
	int mines = 0;
	for(const auto * object : cb.getMyObjects())
		mines += object->ID == Obj::MINE ? 1 : 0;
	int income = 0;
	uint64_t walls = 0; // Without a resident hero, whose army is listed with the heroes.
	for(const auto * town : towns)
	{
		income += town->dailyIncome()[EGameResID::GOLD];
		walls += town->getArmyStrength();
	}
	size_t waiting = 0;
	for(const auto * hero : heroes)
		waiting += hero->getChoices().count();
	const char * mode = heroes.empty() ? "unknown" : leadershipModes::key(newHorizonsHeroes::matchLeadershipMode(heroes.front()));
	logAi->debug("HorizonsAI kingdom %s player %s day %d leadership %s resources %s town income %d towns %d heroes %d mines %d explored %d%% choices waiting %d garrisons %llu",
		moment, cb.getPlayerID()->toString(), cb.getCalendar().getCurrentDay(), mode, cb.getResourceAmount().toString(), income,
		static_cast<int>(towns.size()), static_cast<int>(heroes.size()), mines, exploredPercent(cb), static_cast<int>(waiting),
		static_cast<unsigned long long>(walls));
	// A line for each town and hero twice a turn is for those who study the play.
	if(!logAi->isTraceEnabled())
		return;
	for(const auto * town : towns)
		reportTown(cb, *town, moment);
	for(const auto * hero : heroes)
		reportHero(*hero, moment);
}

namespace
{
/// The nearest own town and the best other army the hero can get to, whether each is safe with it, and the open ground furthest from the enemy.
std::string exitsText(CCallback & cb, const Strategy & strategy, const CGHeroInstance & hero, double narrow, bool endangered)
{
	const auto & paths = strategy.routes(cb, hero);
	const auto & threats = strategy.threats();
	const double power = fieldPower(hero);
	std::ostringstream text;
	for(const auto * town : cb.getTownsInfo())
	{
		const auto * node = paths.getPathInfo(town->visitablePos());
		if(node->reachable() && node->cost <= 3 && (!town->getVisitingHero() || town->getVisitingHero() == &hero))
			text << " town:" << town->id.getNum() << ":" << node->cost << ":" << (threats.endangers(cb, town->visitablePos(), power, narrow) ? "falls" : "holds");
	}
	for(const auto * other : cb.getHeroesInfo())
	{
		const auto * node = paths.getPathInfo(other->visitablePos());
		if(other == &hero || other->isGarrisoned() || !node->reachable() || node->cost > 3)
			continue;
		const double together = (fieldStrength(*other) + fieldStrength(hero)) * std::max(1.0, other->getHeroStrength());
		text << " army:" << other->id.getNum() << ":" << node->cost << ":" << static_cast<int64_t>(fieldPower(*other)) << ":"
			<< (threats.endangers(cb, other->visitablePos(), together, narrow) ? "falls" : "holds");
	}
	if(!endangered)
		return text.str();
	double furthest = 0;
	const auto size = cb.getMapSize();
	int3 tile(0, 0, hero.visitablePos().z);
	for(tile.y = 0; tile.y < size.y; ++tile.y)
		for(tile.x = 0; tile.x < size.x; ++tile.x)
			if(const auto * node = paths.getPathInfo(tile); node->reachable() && !node->turns && node->accessible == EPathAccessibility::ACCESSIBLE)
				furthest = std::max(furthest, threats.respite(tile, power));
	text << " ground:" << furthest;
	return text.str();
}
}

void reportExits(CCallback & cb, const Strategy & strategy, const char * moment)
{
	if(!logAi->isTraceEnabled())
		return;
	std::ostringstream enemies;
	const auto outlook = Threats::enemyOutlook(cb); // Four numbers for each enemy: the hero and its place.
	for(size_t i = 0; i + 3 < outlook.size(); i += 4)
		enemies << " " << outlook[i] << ":" << outlook[i + 1] << ":" << outlook[i + 2] << ":" << outlook[i + 3];
	logAi->trace("HorizonsAI exits %s player %s sees%s", moment, cb.getPlayerID()->toString(), enemies.str());
	const auto & threats = strategy.threats();
	const double narrow = adventureSettings().safety.reachMargin;
	const bool atStart = std::string_view(moment) == "start";
	for(const auto * hero : cb.getHeroesInfo())
	{
		if(hero->isGarrisoned())
			continue;
		const double power = fieldPower(*hero);
		const auto * menace = threats.endangers(cb, hero->visitablePos(), power, narrow);
		logAi->trace("HorizonsAI exits %s hero %d power %.0f enemy %d of power %.0f respite %.2f%s", moment, hero->id.getNum(), power,
			menace ? menace->hero.getNum() : -1, menace ? menace->strength : 0.0, threats.respite(hero->visitablePos(), power),
			atStart ? exitsText(cb, strategy, *hero, narrow, menace != nullptr) : std::string());
	}
}
}
