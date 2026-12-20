/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectUI.h"
#include "GovernorProjectPanels.h"
#include "GovernorResearchUI.h"
#include "TownDevelopmentUI.h"
#include "CCastleInterface.h"
#include "GUIClasses.h"
#include "InfoWindows.h"
#include "../ClientNetPackVisitors.h"
#include "../Client.h"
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
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorProjectRanks.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapObjects/NewHorizonsRecruitmentGrowth.h"
#include "../../lib/networkPacks/GovernorProjectPacks.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/texts/MetaString.h"

namespace governorProjectUI
{
using namespace newHorizonsGovernors;
std::string appointmentDate(const CGTownInstance & town, uint32_t day)
{
	const auto date = town.cb->getCalendar(day);
	auto text = MetaString::createFromTextID("new-horizons.governors.appointment.date");
	text.replaceNumber(date.getDayOfWeek());
	text.replaceNumber(date.getWeek());
	text.replaceNumber(date.getMonth());
	return text.toString(&GAME->translator());
}

std::string interregnumText(const CGTownInstance & town)
{
	const auto ready = townAppointmentReadyDay(town);
	if(ready <= static_cast<uint32_t>(town.cb->getCalendar().getCurrentDay()))
		return {};
	auto text = MetaString::createFromTextID("new-horizons.governors.appointment.interregnum");
	text.replaceRawString(appointmentDate(town, ready));
	return text.toString(&GAME->translator());
}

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
		{
			text += "\nWeekly growth: " + std::to_string(dwelling->normalWeeklyGrowth(0));
			const int percent = newHorizonsRecruitmentGrowth::percentage(callback.getSettings());
			if(percent < 100)
			{
				const auto label = MetaString::createFromTextID("vcmi.optionsTab.recruitmentGrowth.title");
				text += "\n" + label.toString(&GAME->translator()) + ": " + std::to_string(percent) + "%";
			}
		}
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
	{
		const auto interregnum = interregnumText(town);
		text += interregnum.empty() ? "; paused — appoint a governor." : "; paused. " + interregnum;
	}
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
	recruit = governorProjectUI::createDwellingRecruitmentButton(town);
	assignment = std::make_shared<CButton>(Point(24, 391), AnimationPath::builtin("settingsWindow/button190"),
		CButton::tooltip("Appointment",
			"Appoint or relieve this town's governor. Press Shift+J on the adventure map to toggle this town's jurisdiction."),
		this->appoint);
	assignment->setTextOverlay("Appointment", FONT_SMALL, Colors::YELLOW);
	commission = std::make_shared<CButton>(Point(224, 391), AnimationPath::builtin("settingsWindow/button190"),
		CButton::tooltip("Commission Project",
			"Review eligible town and owned holding projects. Spell research is commissioned at the Mage Guild workbench."),
		[town] { governorProjectUI::showDevelopmentCommissions(town); });
	commission->setTextOverlay("Commission Project", FONT_SMALL, Colors::YELLOW);
	exit = std::make_shared<CButton>(Point(568, 402), AnimationPath::builtin("IOKAY.DEF"),
		CButton::tooltip("Return", "Return to the town."), [this] { close(); }, EShortcut::GLOBAL_RETURN);
	refresh(false);
}

void CGovernorProjectWindow::refresh(bool triggerRedraw)
{
	const auto * town = GAME->interface()->cb->getTown(townId);
	if(!town)
		return;
	const bool owned = town->getOwner() == GAME->interface()->playerID;
	const auto key = owned ? governorProjectUI::windowStateKey(*town) : std::string("unowned");
	if(key != lastStateKey)
	{
		lastStateKey = key;
		panelWidgets.clear();
		{
			OBJECT_CONSTRUCTION;
			if(owned)
				governorProjectUI::buildGovernorPanels(*town, panelWidgets);
			else
				panelWidgets.push_back(std::make_shared<CLabel>(320, 170, FONT_MEDIUM, ETextAlignment::CENTER,
					Colors::WHITE, "Town administration is unavailable."));
		}
		if(triggerRedraw)
			redraw();
	}
	recruit->block(!owned || !governorProjectUI::hasRecruitableDwellings(*town));
	assignment->block(!owned || !GAME->interface()->makingTurn);
	commission->block(!owned || !GAME->interface()->makingTurn
		|| !newHorizonsEstates::townSteward(*town) || !GAME->interface()->cb->getGovernorProject(townId).empty());
}

void CGovernorProjectWindow::updateProject(ObjectInstanceID town)
{
	if(town == townId)
		refresh(true);
}

void CGovernorProjectWindow::show(Canvas & to)
{
	refresh(false);
	CWindowObject::show(to);
}

void CGovernorProjectWindow::showAll(Canvas & to)
{
	refresh(false);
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
	if(!pack.completed)
		return;
	const auto local = cl.playerint.find(pack.owner);
	if(local == cl.playerint.end())
		return;
	const auto * owner = dynamic_cast<CPlayerInterface *>(local->second.get());
	const auto * town = owner ? owner->cb->getTown(pack.town) : nullptr;
	if(!town)
		return;
	InfoWindow report;
	report.player = pack.owner;
	report.text = MetaString::createFromTextID("new-horizons.governors.project.completed");
	report.text.replaceTextID(town->getNameTextID());
	report.text.replaceRawString(governorProjectUI::projectName(pack.before));
	visitInfoWindow(report);
}
