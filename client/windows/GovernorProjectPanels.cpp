/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectPanels.h"
#include "GovernorProjectEffects.h"
#include "GovernorProjectUI.h"
#include "GovernorProjectWidgets.h"
#include "HeroExperienceBar.h"
#include "InfoWindows.h"
#include "TownDevelopmentUI.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../render/Colors.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "../widgets/CComponent.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/Calendar.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorAppointments.h"
#include "../../lib/mapObjects/GovernorExperience.h"
#include "../../lib/mapObjects/GovernorProjectRanks.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"

#include <algorithm>
#include <array>
#include <functional>

namespace governorProjectUI
{
namespace
{
using namespace newHorizonsGovernors;

constexpr std::array completedProgramTypes = {
	ProjectType::RESEARCH_PROGRAM,
	ProjectType::PASTURES, ProjectType::FISHERY, ProjectType::CISTERNS, ProjectType::DESERT_WAYSTATIONS,
	ProjectType::STONE_QUARRY, ProjectType::SNOW_ROADS, ProjectType::SALTING_PROGRAM,
	ProjectType::RECLAMATION_PROGRAM, ProjectType::RELAY_STABLES, ProjectType::LIBRARY_OBSERVATORY,
	ProjectType::MYSTIC_POND, ProjectType::DEEP_PORTAL, ProjectType::GATE_RELAY,
	ProjectType::VISITING_FELLOWS, ProjectType::ARCANE_RESERVOIR, ProjectType::STORMCLOUDS,
	ProjectType::MESS_HALL, ProjectType::CAPTAINS_QUARTERS, ProjectType::TAX_REFORM, ProjectType::PUBLIC_WORKS,
	ProjectType::COMMODITY_EXCHANGE, ProjectType::FORESTRY, ProjectType::ARMORY_DRILLS,
	ProjectType::OSSUARY_RITES, ProjectType::POST_HORSES, ProjectType::ROYAL_STABLES, ProjectType::FOUNTAIN_PILGRIMAGE,
	ProjectType::FIRE_ADEPTS, ProjectType::INFERNAL_PACT, ProjectType::AMPLIFIER_ATTUNEMENT, ProjectType::PORTAL_ATTUNEMENT,
	ProjectType::WAR_SEMINARS, ProjectType::BALLISTA_CREWS, ProjectType::BLOOD_RITES, ProjectType::PHOENIX_ROOKERY
};

class PopupRegion final : public CIntObject
{
	std::function<void()> onPopup;
public:
	PopupRegion(const Rect & area, std::function<void()> popup)
		: CIntObject(SHOW_POPUP), onPopup(std::move(popup))
	{
		pos = area + pos.topLeft();
	}
	void showPopupWindow(const Point &) override
	{
		if(onPopup)
			onPopup();
	}
};

std::string daysText(int64_t days)
{
	return std::to_string(days) + (days == 1 ? " day" : " days");
}

std::string governorPopupText(const CGTownInstance & town)
{
	const auto callback = GAME->interface()->cb;
	const auto * hero = newHorizonsEstates::townSteward(town);
	const auto day = callback->getCalendar().getCurrentDay();
	std::string text = "Governor: " + (hero ? GAME->translator().translate(hero->getNameTextID()) : "Office vacant");
	const auto ready = townAppointmentReadyDay(town);
	if(ready > static_cast<uint32_t>(day))
		text += "\nInterregnum: appointments reopen on day " + std::to_string(ready) + ".";
	if(hero && projectTracksEnabled(*town.cb))
		text += isServing(town)
			? "\nWithin the jurisdiction. Project work, administrative XP and governor benefits are active."
			: "\nOutside the jurisdiction. Project work, administrative XP and governor benefits pause.";
	else if(hero)
		text += isServing(town)
			? "\nResident in this town. Administrative XP, benefits and eligible project work are active."
			: canWorkOnProject(town)
				? "\nWithin the district. Project work can advance. Administrative XP and appointment benefits require town residence."
				: "\nOutside the jurisdiction. Project work, administrative XP and governor benefits pause.";
	for(const auto * resident : {town.getVisitingHero(), town.getGarrisonHero()})
		if(resident && resident->getOwner() == town.getOwner())
		{
			const auto heroReady = heroAppointmentReadyDay(*resident);
			if(heroReady > static_cast<uint32_t>(day))
				text += "\n" + GAME->translator().translate(resident->getNameTextID())
					+ " may be appointed from day " + std::to_string(heroReady) + ".";
		}
	const auto lastService = callback->getGovernorLastServiceDay(town.id);
	if(lastService > 0)
		text += "\nLast eligible governor dawn: day " + std::to_string(lastService) + ".";
	text += "\nOrdinary production continues during absence or interregnum.";
	return text;
}

std::string experiencePopupText(const CGTownInstance & town, const CGHeroInstance & hero)
{
	const auto curLvlExp = LIBRARY->heroh->reqExp(hero.level);
	const auto nextLvlExp = LIBRARY->heroh->reqExp(hero.level + 1);
	const auto progress = hero.exp > curLvlExp ? hero.exp - curLvlExp : 0;
	const auto span = nextLvlExp > curLvlExp ? nextLvlExp - curLvlExp : 1;
	const auto needed = nextLvlExp > hero.exp ? nextLvlExp - hero.exp : 0;
	return townDevelopmentUI::governorExperienceText(town, hero)
		+ "\n\nCurrent level progress: " + std::to_string(progress) + " / " + std::to_string(span)
		+ "\nNext level requires " + std::to_string(nextLvlExp) + " total experience ("
		+ std::to_string(needed) + " needed).";
}

std::string projectPopupText(const CGTownInstance & town, const ProjectState & project)
{
	if(project.empty())
		return "No active project.\nUse Commission Project below to start town or holding development, or visit the Mage Guild workbench for spell research.";
	const auto quote = projectQuote(town, project.type, project.target, project.spell, project.targetTiles, project.focus);
	const int guardQuota = project.type == ProjectType::MINE_GUARDS
		? (quote ? quote->nextCapacity : guardProgramCapacity(town, project.target)) : 0;
	std::string text = projectTitle(project) + " — " + targetDescription(project.type, project.targetLevel, guardQuota)
		+ "\n" + progressText(town, project)
		+ "\nWork: " + workText(project.completedWork) + " / " + workText(project.requiredWork)
		+ "\nPaid: " + costText(project.paidCost)
		+ "\n" + rateText(town, project.type, project.spell);
	if(quote && quote->targetLevel == project.targetLevel)
		text += "\n\nResult: " + projectEffect(town, project, *quote);
	else if(project.type == ProjectType::MINE_GUARDS)
		text += "\n\nResult: " + mineGuardEffect(project.target, guardQuota);
	return text;
}

std::string developmentPopupText(const CGTownInstance & town, ProjectType type, int displayRank)
{
	ProjectState track;
	track.type = type;
	track.target = town.id;
	const std::string heading = type == ProjectType::FORTIFICATIONS
		? "Fortification Development " + romanStep(displayRank)
		: projectName(track) + " " + romanStep(displayRank - 1);
	std::string text = heading;
	if(type == ProjectType::FORTIFICATIONS)
	{
		const auto bonus = fortificationHitPointsBonus(town);
		text += "\nTown walls and gate gain +" + std::to_string(bonus) + " HP in sieges.";
		return text;
	}
	if(type == ProjectType::CISTERNS && terrainProvisioningEnabled(*town.cb))
	{
		const auto capacity = cisternBufferCapacity(town, displayRank);
		text += "\nCisterns refill up to " + std::to_string(capacity)
			+ " Buffer Spell Points for friendly heroes at dawn on claimed Sand. A smaller hero cap takes precedence."
			+ "\nThis service requires the governor within the district.";
		return text;
	}
	ProjectQuote currentQuote;
	currentQuote.targetLevel = displayRank;
	const auto summary = shortProjectEffect(type, currentQuote, &town);
	if(!summary.empty())
		text += "\n" + summary;
	return text;
}

void buildGovernorPanel(const CGTownInstance & town, std::vector<std::shared_ptr<CIntObject>> & widgets)
{
	const Rect panel(24, 48, 592, 80);
	widgets.push_back(std::make_shared<TransparentFilledRectangle>(panel,
		ColorRGBA(30, 15, 6, 75), ColorRGBA(145, 111, 71)));

	const auto * hero = newHorizonsEstates::townSteward(town);
	if(hero)
	{
		widgets.push_back(std::make_shared<CAnimImage>(AnimationPath::builtin("PortraitsLarge"), hero->getIconIndex(), 0, 32, 56));
		widgets.push_back(std::make_shared<CLabel>(100, 62, FONT_MEDIUM, ETextAlignment::TOPLEFT,
			Colors::YELLOW, GAME->translator().translate(hero->getNameTextID()), 218));
		const std::string role = "Level " + std::to_string(hero->level) + " " + hero->getHeroClass()->getNameTranslated();
		widgets.push_back(std::make_shared<CLabel>(100, 84, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, role, 218));
		const std::string status = isServing(town) ? "Serving in jurisdiction"
			: (!projectTracksEnabled(*town.cb) && canWorkOnProject(town) ? "In district: work active" : "Away: work paused");
		widgets.push_back(std::make_shared<CLabel>(100, 104, FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE, status, 218));

		const auto curLvlExp = LIBRARY->heroh->reqExp(hero->level);
		const auto nextLvlExp = LIBRARY->heroh->reqExp(hero->level + 1);
		const auto progress = hero->exp > curLvlExp ? hero->exp - curLvlExp : 0;
		const auto span = nextLvlExp > curLvlExp ? nextLvlExp - curLvlExp : 1;
		const auto breakdown = serviceExperienceBreakdown(town, *hero);
		const bool serving = isServing(town);
		const int64_t daily = serving ? breakdown.total : 0;

		widgets.push_back(std::make_shared<CLabel>(330, 60, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, "Experience"));
		widgets.push_back(std::make_shared<CLabel>(608, 60, FONT_SMALL, ETextAlignment::TOPRIGHT, Colors::WHITE,
			std::to_string(progress) + " / " + std::to_string(span)));
		auto bar = std::make_shared<HeroExperienceBar>(Point(330, 80), Point(278, 12), HeroExperienceBar::BarTone::BLUE);
		bar->setProgress(static_cast<double>(progress) / static_cast<double>(span));
		widgets.push_back(std::move(bar));
		widgets.push_back(std::make_shared<CLabel>(330, 99, FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE,
			"+" + std::to_string(daily) + " per day"));
		if(serving && daily > 0 && nextLvlExp > hero->exp)
		{
			const int64_t daysToLevel = (nextLvlExp - hero->exp + daily - 1) / daily;
			widgets.push_back(std::make_shared<CLabel>(608, 99, FONT_TINY, ETextAlignment::TOPRIGHT, Colors::WHITE,
				"Level " + std::to_string(hero->level + 1) + " in " + daysText(daysToLevel)));
		}
		else if(!serving)
		{
			widgets.push_back(std::make_shared<CLabel>(608, 99, FONT_TINY, ETextAlignment::TOPRIGHT, Colors::WHITE, "Paused"));
		}

		const auto townId = town.id;
		widgets.push_back(std::make_shared<PopupRegion>(Rect(24, 48, 300, 80), [townId]
		{
			if(const auto * t = GAME->interface()->cb->getTown(townId))
				CRClickPopup::createAndPush(governorPopupText(*t));
		}));
		widgets.push_back(std::make_shared<PopupRegion>(Rect(324, 48, 292, 80), [townId]
		{
			if(const auto * t = GAME->interface()->cb->getTown(townId))
				if(const auto * h = newHorizonsEstates::townSteward(*t))
					CRClickPopup::createAndPush(experiencePopupText(*t, *h));
		}));
		return;
	}

	widgets.push_back(std::make_shared<TransparentFilledRectangle>(Rect(32, 56, 58, 64),
		ColorRGBA(24, 18, 14, 255), ColorRGBA(145, 111, 71)));
	widgets.push_back(std::make_shared<CLabel>(100, 66, FONT_MEDIUM, ETextAlignment::TOPLEFT, Colors::YELLOW, "Office vacant"));
	const auto day = GAME->interface()->cb->getCalendar().getCurrentDay();
	const auto ready = townAppointmentReadyDay(town);
	const std::string sub = ready > static_cast<uint32_t>(day)
		? "Interregnum until day " + std::to_string(ready)
		: "No governor appointed";
	widgets.push_back(std::make_shared<CLabel>(100, 92, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, sub, 500));
	const auto townId = town.id;
	widgets.push_back(std::make_shared<PopupRegion>(panel, [townId]
	{
		if(const auto * t = GAME->interface()->cb->getTown(townId))
			CRClickPopup::createAndPush(governorPopupText(*t));
	}));
}

void buildProjectWorkProgress(const CGTownInstance & town, const ProjectState & project,
	std::vector<std::shared_ptr<CIntObject>> & widgets)
{
	const auto * hero = newHorizonsEstates::townSteward(town);
	const bool paused = !hero || !canWorkOnProject(town)
		|| mineGuardProjectPaused(town, project) || !canAdvanceProject(town, project);
	const auto rate = workPerDawn(town, project.type, project.spell);
	const int64_t doneWhole = project.completedWork / WORK_SCALE;
	const int64_t reqWhole = project.requiredWork / WORK_SCALE;

	widgets.push_back(std::make_shared<CLabel>(330, 152, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, "Project Work"));
	widgets.push_back(std::make_shared<CLabel>(608, 152, FONT_SMALL, ETextAlignment::TOPRIGHT, Colors::WHITE,
		std::to_string(doneWhole) + " / " + std::to_string(reqWhole)));
	auto bar = std::make_shared<HeroExperienceBar>(Point(330, 172), Point(278, 12),
		paused ? HeroExperienceBar::BarTone::GREY : HeroExperienceBar::BarTone::AMBER);
	bar->setProgress(static_cast<double>(project.completedWork) / static_cast<double>(std::max<int64_t>(1, project.requiredWork)));
	widgets.push_back(std::move(bar));

	const std::string leftNote = !paused
		? "+" + std::to_string(rate / WORK_SCALE) + " per day"
		: (!hero ? "Paused: no governor"
			: !canWorkOnProject(town) ? "Paused: governor away"
			: mineGuardProjectPaused(town, project) ? "Paused: mine full"
			: "Paused: target ineligible");
	widgets.push_back(std::make_shared<CLabel>(330, 191, FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE, leftNote));
	if(!paused && rate > 0)
	{
		const int64_t daysLeft = (std::max<int64_t>(0, project.requiredWork - project.completedWork) + rate - 1) / rate;
		widgets.push_back(std::make_shared<CLabel>(608, 191, FONT_TINY, ETextAlignment::TOPRIGHT, Colors::WHITE,
			daysText(daysLeft) + " left"));
	}
}

void buildProjectPanel(const CGTownInstance & town, std::vector<std::shared_ptr<CIntObject>> & widgets)
{
	const Rect panel(24, 140, 592, 80);
	widgets.push_back(std::make_shared<TransparentFilledRectangle>(panel,
		ColorRGBA(30, 15, 6, 75), ColorRGBA(145, 111, 71)));
	const auto townId = town.id;
	const auto project = GAME->interface()->cb->getGovernorProject(townId);
	if(project.empty())
	{
		widgets.push_back(std::make_shared<CLabel>(36, 166, FONT_MEDIUM, ETextAlignment::TOPLEFT, Colors::WHITE, "No active project"));
		widgets.push_back(std::make_shared<CLabel>(36, 192, FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE,
			"Use Commission Project below to begin work."));
		widgets.push_back(std::make_shared<PopupRegion>(panel, [townId]
		{
			if(const auto * t = GAME->interface()->cb->getTown(townId))
				CRClickPopup::createAndPush(projectPopupText(*t, GAME->interface()->cb->getGovernorProject(townId)));
		}));
		return;
	}

	const Point art(36, 158);
	if(auto icon = loadProjectIcon(project.type))
		widgets.push_back(std::make_shared<CPicture>(icon, art));
	appendRankBadge(widgets, art + GOVERNOR_ICON_SIZE - Point(1, 1), projectRankBadge(project.type, project.targetLevel));
	widgets.push_back(std::make_shared<CLabel>(90, 166, FONT_SMALL, ETextAlignment::CENTERLEFT,
		Colors::YELLOW, projectTitle(project), 232));

	const auto quote = projectQuote(town, project.type, project.target, project.spell, project.targetTiles, project.focus);
	const auto * targetObj = GAME->interface()->cb->getObj(project.target, false);
	if(quote)
	{
		if(const auto rateInfo = shortResourceRate(project.type, *quote, targetObj))
			appendInlineResourceRate(widgets, Point(90, 190), FONT_SMALL, 322, *rateInfo);
		else
			widgets.push_back(std::make_shared<CLabel>(90, 190, FONT_SMALL, ETextAlignment::CENTERLEFT,
				Colors::WHITE, shortProjectEffect(project.type, *quote, targetObj), 232));
	}
	else if(project.type == ProjectType::MINE_GUARDS)
	{
		widgets.push_back(std::make_shared<CLabel>(90, 190, FONT_SMALL, ETextAlignment::CENTERLEFT,
			Colors::WHITE, mineGuardEffect(project.target, guardProgramCapacity(town, project.target)), 232));
	}

	buildProjectWorkProgress(town, project, widgets);
	widgets.push_back(std::make_shared<PopupRegion>(panel, [townId]
	{
		if(const auto * t = GAME->interface()->cb->getTown(townId))
		{
			const auto active = GAME->interface()->cb->getGovernorProject(townId);
			CInfoWindow::TCompsInfo comps;
			for(ResourceSet::nziterator res(active.paidCost); res.valid(); res++)
				comps.push_back(std::make_shared<CComponent>(ComponentType::RESOURCE, res->resType, res->resVal, CComponent::small));
			CRClickPopup::createAndPush(projectPopupText(*t, active), comps);
		}
	}));
}

void buildDevelopmentsPanel(const CGTownInstance & town, std::vector<std::shared_ptr<CIntObject>> & widgets)
{
	const Rect panel(24, 232, 592, 80);
	widgets.push_back(std::make_shared<TransparentFilledRectangle>(panel,
		ColorRGBA(30, 15, 6, 75), ColorRGBA(145, 111, 71)));
	widgets.push_back(std::make_shared<CLabel>(34, 240, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, "Developments"));

	struct CompletedItem
	{
		ProjectType type;
		int rank;
		std::string badge;
	};
	std::vector<CompletedItem> items;
	const int fortLevel = GAME->interface()->cb->getGovernorDevelopmentLevel(town.id);
	if(fortLevel > 0)
		items.push_back({ProjectType::FORTIFICATIONS, fortLevel, romanStep(fortLevel)});
	for(const auto type : completedProgramTypes)
		if(const int rank = currentLevel(town, type); rank > 0)
			items.push_back({type, rank, romanStep(rank - 1)});

	if(items.empty())
	{
		widgets.push_back(std::make_shared<CLabel>(34, 270, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "None yet."));
		return;
	}

	const int count = static_cast<int>(items.size());
	const int step = count <= 11 ? 50 : std::max(36, (572 - GOVERNOR_ICON_SIZE.x) / std::max(1, count - 1));
	const auto townId = town.id;
	for(int i = 0; i < count; ++i)
	{
		const Point pos(34 + i * step, 260);
		if(pos.x + GOVERNOR_ICON_SIZE.x > panel.right() - 6)
			break;
		if(auto icon = loadProjectIcon(items[i].type))
			widgets.push_back(std::make_shared<CPicture>(icon, pos));
		appendRankBadge(widgets, pos + GOVERNOR_ICON_SIZE - Point(1, 1), items[i].badge);
		const auto type = items[i].type;
		const int rank = items[i].rank;
		widgets.push_back(std::make_shared<PopupRegion>(Rect(pos, GOVERNOR_ICON_SIZE), [townId, type, rank]
		{
			if(const auto * t = GAME->interface()->cb->getTown(townId))
				CRClickPopup::createAndPush(developmentPopupText(*t, type, rank));
		}));
	}
}
}

std::string windowStateKey(const CGTownInstance & town)
{
	const auto callback = GAME->interface()->cb;
	const auto * hero = newHorizonsEstates::townSteward(town);
	const auto project = callback->getGovernorProject(town.id);
	std::string key = std::to_string(town.getOwner().getNum())
		+ "|" + std::to_string(callback->getCalendar().getCurrentDay())
		+ "|" + std::to_string(townAppointmentReadyDay(town))
		+ "|" + std::to_string(callback->getGovernorDevelopmentLevel(town.id));
	if(hero)
		key += "|" + std::to_string(hero->id.getNum()) + ":" + std::to_string(hero->level)
			+ ":" + std::to_string(hero->exp) + ":" + std::to_string(isServing(town))
			+ ":" + std::to_string(canWorkOnProject(town));
	key += "|" + std::to_string(static_cast<int>(project.type)) + ":" + std::to_string(project.target.getNum())
		+ ":" + std::to_string(project.targetLevel) + ":" + std::to_string(project.completedWork)
		+ ":" + std::to_string(project.requiredWork);
	for(const auto type : completedProgramTypes)
		if(const int rank = currentLevel(town, type); rank > 0)
			key += "," + std::to_string(static_cast<int>(type)) + "=" + std::to_string(rank);
	return key;
}

void buildGovernorPanels(const CGTownInstance & town, std::vector<std::shared_ptr<CIntObject>> & widgets)
{
	buildGovernorPanel(town, widgets);
	buildProjectPanel(town, widgets);
	buildDevelopmentsPanel(town, widgets);
}
}
