/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectUI.h"
#include "GovernorResearchUI.h"
#include "TownDevelopmentUI.h"
#include "CCastleInterface.h"
#include "GUIClasses.h"
#include "InfoWindows.h"
#include "../ClientNetPackVisitors.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "render/IImage.h"
#include "../widgets/Buttons.h"
#include "../widgets/TextControls.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/SiegeInfo.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/Calendar.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/filesystem/Filesystem.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorAppointments.h"
#include "../../lib/mapObjects/GovernorFoundry.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorProjectRanks.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/networkPacks/GovernorProjectPacks.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/texts/MetaString.h"

namespace
{
using namespace newHorizonsGovernors;
using namespace governorProjectUI;

std::string completedProgramsText(const CGTownInstance & town)
{
	std::string text;
	for(const auto type : {ProjectType::RESEARCH_PROGRAM,
		ProjectType::PASTURES, ProjectType::FISHERY, ProjectType::CISTERNS, ProjectType::FOUNDRY, ProjectType::DESERT_WAYSTATIONS,
		ProjectType::STONE_QUARRY, ProjectType::SNOW_ROADS, ProjectType::SALTING_PROGRAM,
		ProjectType::RECLAMATION_PROGRAM, ProjectType::RELAY_STABLES, ProjectType::LIBRARY_OBSERVATORY,
		ProjectType::MYSTIC_POND, ProjectType::DEEP_PORTAL, ProjectType::GATE_RELAY,
		ProjectType::VISITING_FELLOWS, ProjectType::ARCANE_RESERVOIR, ProjectType::STORMCLOUDS,
		ProjectType::MESS_HALL, ProjectType::CAPTAINS_QUARTERS, ProjectType::TAX_REFORM, ProjectType::PUBLIC_WORKS,
		ProjectType::COMMODITY_EXCHANGE, ProjectType::FORESTRY, ProjectType::ARMORY_DRILLS,
		ProjectType::OSSUARY_RITES})
	{
		const auto rank = currentLevel(town, type);
		if(rank <= 0)
			continue;
		ProjectState track;
		track.type = type;
		text += "\n" + projectName(track) + " " + romanStep(rank - 1);
	}
	return text.empty() ? text : "\n\nCompleted programs" + text;
}

std::string administrationText(const CGTownInstance & town)
{
	if(town.getOwner() != GAME->interface()->playerID)
		return "Town administration is unavailable.";
	const auto callback = GAME->interface()->cb;
	const auto * hero = newHorizonsEstates::townSteward(town);
	std::string text = "Governor: " + (hero ? GAME->translator().translate(hero->getNameTextID()) : "Office vacant");
	if(hero)
		text += "\n" + townDevelopmentUI::governorExperienceText(town, *hero);
	const auto day = callback->getCalendar().getCurrentDay();
	const auto ready = townAppointmentReadyDay(town);
	if(ready > static_cast<uint32_t>(day))
		text += "\nInterregnum: appointments reopen on day " + std::to_string(ready) + ".";
	if(hero && projectTracksEnabled(*town.cb))
		text += isServing(town) ? "\nWithin the jurisdiction. Project work, administrative XP and governor benefits are active."
			: "\nOutside the jurisdiction. Project work, administrative XP and governor benefits pause.";
	else if(hero)
		text += isServing(town) ? "\nResident in this town. Administrative XP, benefits and eligible project work are active."
			: canWorkOnProject(town) ? "\nWithin the district. Project work can advance. Administrative XP and appointment benefits require town residence."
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
	text += lastService > 0 ? "\nLast eligible governor dawn: day " + std::to_string(lastService) + "."
		: "\nNo eligible governor dawn recorded.";
	text += hero ? "\nNext eligible project dawn: while inside this town's own jurisdiction."
		: "\nFirst eligible project dawn: after appointment, while inside this town's own jurisdiction.";
	text += "\nOrdinary production continues during absence or interregnum.";
	text += "\nShift+J toggles this town's jurisdiction on the adventure map.";
	text += "\n\nFortification development: " + romanStep(callback->getGovernorDevelopmentLevel(town.id));
	text += completedProgramsText(town);
	const auto project = callback->getGovernorProject(town.id);
	if(project.empty())
		return text + "\n\nProject slot: idle. Spell research is commissioned at the Mage Guild workbench.";
	const auto quote = projectQuote(town, project.type, project.target, project.spell, project.targetTiles, project.focus);
	const int guardQuota = project.type == ProjectType::MINE_GUARDS
		? (quote ? quote->nextCapacity : guardProgramCapacity(town, project.target)) : 0;
	text += "\n\n" + projectTitle(project)
		+ " — " + targetDescription(project.type, project.targetLevel, guardQuota) + "\n" + governorProjectUI::progressText(town, project);
	text += "\nWork: " + workText(project.completedWork) + " / " + workText(project.requiredWork);
	text += "\nPaid: " + governorProjectUI::costText(project.paidCost) + "\n" + rateText(town, project.type, project.spell);
	if(quote && quote->targetLevel == project.targetLevel)
		text += "\n\nResult: " + projectEffect(town, project, *quote);
	else if(project.type == ProjectType::MINE_GUARDS)
		text += "\n\nResult: " + governorProjectUI::mineGuardEffect(project.target, guardQuota);
	return text;
}

std::string completedProvisioningDetails(const CGTownInstance & town)
{
	if(!terrainProvisioningEnabled(*town.cb))
		return {};

	std::string details;
	const auto cisternRank = currentLevel(town, ProjectType::CISTERNS);
	if(cisternRank > 0)
	{
		const auto capacity = cisternBufferCapacity(town, cisternRank);
		details += "\nCisterns refill up to " + std::to_string(capacity)
			+ " Buffer Spell Points for friendly heroes at dawn on claimed Sand. A smaller hero cap takes precedence.";
	}

	const auto foundryRank = currentLevel(town, ProjectType::FOUNDRY);
	if(foundryRank > 0)
	{
		const auto weeklyCapacity = effectiveTerrainProjectStep(town, ProjectType::FOUNDRY, foundryRank);
		details += "\nFoundry supplies up to " + std::to_string(weeklyCapacity)
			+ " Ammo Cart Stores per week across your heroes visiting or garrisoned here at dawn. Each Cart's capacity applies."
			"\nStores remaining this week: " + std::to_string(foundryStoresRemaining(town)) + ".";
	}

	if(details.empty())
		return {};
	return "\n\nRegional supplies" + details + "\nThese services require the governor within the district.";
}

class GovernorDetailsArea final : public CIntObject
{
	ObjectInstanceID townId;
public:
	explicit GovernorDetailsArea(ObjectInstanceID town) : CIntObject(SHOW_POPUP), townId(town)
	{
		pos = Rect(24, 58, 592, 268) + pos.topLeft();
	}
	void showPopupWindow(const Point &) override
	{
		const auto * town = GAME->interface()->cb->getTown(townId);
		if(town && town->getOwner() == GAME->interface()->playerID)
			CRClickPopup::createAndPush(administrationText(*town) + completedProvisioningDetails(*town));
	}
};
}

namespace governorProjectUI
{
std::string costText(const ResourceSet & cost)
{
	std::string text;
	for(ResourceSet::nziterator resource(cost); resource.valid(); resource++)
	{
		if(!text.empty())
			text += " + ";
		text += std::to_string(resource->resVal) + " " + resource->resType.toResource()->getNameTranslated();
	}
	return text.empty() ? "no resources" : text;
}

std::string holdingDetails(const CGObjectInstance & object)
{
	const auto & callback = *GAME->interface()->cb;
	if(!projectsEnabled(callback) || !callback.getObj(object.id, false))
		return {};
	const auto * mine = dynamic_cast<const CGMine *>(&object);
	const auto * dwelling = dynamic_cast<const CGDwelling *>(&object);
	if(!mine && (!dwelling || (object.ID != Obj::CREATURE_GENERATOR1 && object.ID != Obj::CREATURE_GENERATOR4)))
		return {};

	std::string text;
	const bool owned = object.getOwner().isValidPlayer() && object.getOwner() == GAME->interface()->playerID;
	const auto development = callback.getGovernorDevelopmentLevel(object.id);
	if(development > 0)
	{
		text = "Development " + romanStep(development);
		if(mine && !owned && object.getOwner().isValidPlayer())
			text += "\nDaily production: " + mineIncomeText(*mine, mine->getProducedQuantity());
		else if(dwelling && dwelling->creatures.size() == 1)
			text += "\nWeekly growth: " + std::to_string(dwelling->normalWeeklyGrowth(0));
	}
	if(mine && owned)
	{
		if(!text.empty())
			text += "\n";
		text += "Daily production: " + mineIncomeText(*mine, mine->dailyIncome()[mine->producedResource]);
	}
	if(owned && dwelling && development >= 2)
		text += "\nDevelopment III permits paid recruitment at its governing town while both share an owner, using this dwelling's shared stock.";
	if(!owned)
		return text;

	const auto townId = callback.getGovernorJurisdictionObject(object.id);
	if(const auto * town = townId.hasValue() ? callback.getTown(townId) : nullptr)
	{
		if(!text.empty())
			text += "\n";
		text += "Administered by " + town->getObjectName().toString(&GAME->translator());
		const auto guardRank = currentLevel(*town, ProjectType::GUARD_PROGRAM, object.id);
		if(mine && guardRank > 0)
			text += "\nMine Guard Program " + romanStep(guardRank - 1);
		const auto project = callback.getGovernorProject(townId);
		if(project.target == object.id)
		{
			text += "\n" + projectName(project) + "\n" + progressText(*town, project);
			if(project.type == ProjectType::MINE_GUARDS)
				text += "\n" + mineGuardEffect(project.target, guardProgramCapacity(*town, project.target));
			if(mine && project.type == ProjectType::MINE)
				if(const auto quote = projectQuote(*town, project.type, project.target);
					quote && quote->targetLevel == project.targetLevel)
					text += "\n" + projectedMineIncomeText(*mine, *quote);
		}
	}
	return text;
}

std::string progressText(const CGTownInstance & town, const newHorizonsGovernors::ProjectState & project)
{
	if(project.empty())
		return "Project slot: idle.";
	const auto rate = newHorizonsGovernors::workPerDawn(town, project.type, project.spell);
	std::string text = std::to_string(project.completedWork * 100 / std::max<int64_t>(1, project.requiredWork)) + "% complete";
	if(rate > 0)
		text += " — estimated " + std::to_string((project.requiredWork - project.completedWork + rate - 1) / rate) + " eligible dawns";
	if(!newHorizonsEstates::townSteward(town))
		text += "; paused — appoint a governor.";
	else if(!newHorizonsGovernors::canWorkOnProject(town))
		text += "; paused — governor must return inside this town's jurisdiction.";
	else if(newHorizonsGovernors::mineGuardProjectPaused(town, project))
		text += "; paused — no protected or free mine army slot; paid work is retained.";
	else if(!newHorizonsGovernors::canAdvanceProject(town, project))
		text += "; target is currently ineligible.";
	return text;
}


}

CGovernorProjectWindow::CGovernorProjectWindow(ObjectInstanceID town, std::function<void()> appoint)
	: CWindowObject(BORDERED, ImagePath::builtin("newHorizonsAdventureGuildBackground.png")), townId(town), appoint(std::move(appoint))
{
	OBJECT_CONSTRUCTION;
	title = std::make_shared<CLabel>(320, 24, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW, "Town Governor", 592);
	summary = std::make_shared<CTextBox>("", Rect(24, 58, 592, 268), 1);
	help = std::make_shared<GovernorDetailsArea>(town);
	recruit = governorProjectUI::createDwellingRecruitmentButton(town);
	assignment = std::make_shared<CButton>(Point(24, 391), AnimationPath::builtin("settingsWindow/button190"),
		CButton::tooltip("Appointment", "Appoint or relieve this town's governor."), this->appoint);
	assignment->setTextOverlay("Appointment", FONT_SMALL, Colors::YELLOW);
	commission = std::make_shared<CButton>(Point(224, 391), AnimationPath::builtin("settingsWindow/button190"),
		CButton::tooltip("Commission Project", "Review eligible town and owned holding projects."), [town] { showDevelopmentCommissions(town); });
	commission->setTextOverlay("Commission Project", FONT_SMALL, Colors::YELLOW);
	exit = std::make_shared<CButton>(Point(568, 402), AnimationPath::builtin("IOKAY.DEF"),
		CButton::tooltip("Return", "Return to the town."), [this] { close(); }, EShortcut::GLOBAL_RETURN);
	refresh();
}

void CGovernorProjectWindow::refresh()
{
	const auto * town = GAME->interface()->cb->getTown(townId);
	if(!town)
		return;
	const bool owned = town->getOwner() == GAME->interface()->playerID;
	const auto text = owned ? administrationText(*town) : "Town administration is unavailable.";
	if(text != lastSummary)
	{
		lastSummary = text;
		summary->setText(text);
	}
	recruit->block(!owned || !governorProjectUI::hasRecruitableDwellings(*town));
	assignment->block(!owned || !GAME->interface()->makingTurn);
	commission->block(!owned || !GAME->interface()->makingTurn
		|| !newHorizonsEstates::townSteward(*town) || !GAME->interface()->cb->getGovernorProject(townId).empty());
}

void CGovernorProjectWindow::updateProject(ObjectInstanceID town)
{
	if(town == townId)
		refresh();
}

void CGovernorProjectWindow::show(Canvas & to)
{
	refresh();
	CWindowObject::show(to);
}

void CGovernorProjectWindow::showAll(Canvas & to)
{
	refresh();
	CWindowObject::showAll(to);
}

void ApplyClientNetPackVisitor::visitGovernorProjectChanged(GovernorProjectChanged & pack)
{
	SetResources notification;
	notification.player = pack.owner;
	visitSetResources(notification);
	if(settings["session"]["headless"].Bool())
		return;
	for(const auto & window : ENGINE->windows().findWindows<CGovernorProjectWindow>())
		window->updateProject(pack.town);
	for(const auto & window : ENGINE->windows().findWindows<CGovernorResearchWindow>())
		window->updateResearch(pack.town);
	for(const auto & window : ENGINE->windows().findWindows<CCastleInterface>())
		if(window->town->id == pack.town)
			window->refreshIncome();
}
