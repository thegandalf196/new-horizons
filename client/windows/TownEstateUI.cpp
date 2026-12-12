/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownEstateUI.h"
#include "../../lib/mapObjects/TownSpecialization.h"
#include "TownDevelopmentUI.h"
#include "GovernorProjectUI.h"
#include "CCastleInterface.h"
#include "CMarketWindow.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../widgets/TextControls.h"
#include "../widgets/MiscWidgets.h"
#include "render/Canvas.h"
#include "GUIClasses.h"
#include "InfoWindows.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/WindowHandler.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/Calendar.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTownHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorAppointments.h"
#include "../../lib/mapObjects/NewHorizonsEstatesPolicy.h"
#include "../../lib/mapObjects/TownIncomeBreakdown.h"
#include "../../lib/texts/MetaString.h"

#include <array>

namespace
{
class TownGovernorAccess final : public LRClickableArea
{
	ObjectInstanceID townId;

	const CGTownInstance * currentTown() const
	{
		const auto * town = GAME->interface()->cb->getTown(townId);
		return town && town->getOwner() == GAME->interface()->playerID ? town : nullptr;
	}

	void drawCrown(Canvas & to) const
	{
		const auto * town = currentTown();
		if(!town)
			return;
		const bool appointed = newHorizonsEstates::townSteward(*town) != nullptr;
		const ColorRGBA face = appointed ? ColorRGBA(255, 215, 0) : ColorRGBA(220, 45, 38);
		const ColorRGBA highlight = appointed ? ColorRGBA(255, 245, 170) : ColorRGBA(255, 145, 115);
		const ColorRGBA rim(55, 34, 15);
		static constexpr std::array<const char *, 9> rows = {
			"......D......",
			"D....DHD....D",
			"DD..DGGGD..DD",
			"DGD.DGGGD.DGD",
			".DGDGGGGGDGD.",
			".DGGGGGGGGGD.",
			"..DHHHHHHHD..",
			"..DGGGGGGGD..",
			"..DDDDDDDDD..",
		};
		for(int y = 0; y < static_cast<int>(rows.size()); ++y)
			for(int x = 0; x < 13;)
			{
				const char pixel = rows[y][x];
				const int first = x++;
				while(x < 13 && rows[y][x] == pixel)
					++x;
				if(pixel != '.')
					to.drawColor(Rect(pos.x + 2 + first, pos.y + 2 + y, x - first, 1),
						pixel == 'D' ? rim : pixel == 'H' ? highlight : face);
			}
	}

public:
	TownGovernorAccess(const CGTownInstance & town, const Rect & area)
		: LRClickableArea(area), townId(town.id) {}

	void clickPressed(const Point &) override
	{
		if(const auto * town = currentTown())
			townEstateUI::showAdministration(*town);
	}

	void showPopupWindow(const Point &) override
	{
		const auto * town = currentTown();
		if(!town)
			return;
		const auto * governor = newHorizonsEstates::townSteward(*town);
		const bool governorRules = newHorizonsGovernors::enabled(*town->cb);
		const std::string office = governorRules ? "Governor" : "Steward";
		std::string help = governor ? office + ": " + GAME->translator().translate(governor->getNameTextID())
			: governorRules ? "The governor's office is vacant." : "This town has no steward.";
		if(governor && governorRules)
			help += "\n" + townDevelopmentUI::governorExperienceText(*town, *governor);
		else if(governorRules)
		{
			const auto interregnum = governorProjectUI::interregnumText(*town);
			if(!interregnum.empty())
				help += "\n" + interregnum;
		}
		help += "\n\nClick this town portrait or press S to manage administration.";
		CRClickPopup::createAndPush(CInfoWindow::genText("Town " + office, help));
	}

	void show(Canvas & to) override { drawCrown(to); }
	void showAll(Canvas & to) override { drawCrown(to); }
};

std::vector<const CGHeroInstance *> eligibleStewards(const CGTownInstance & town)
{
	std::vector<const CGHeroInstance *> result;
	for(const auto * hero : GAME->interface()->cb->getHeroesInfo())
		if(newHorizonsEstates::eligibleSteward(hero)
			&& (!newHorizonsGovernors::enabled(*town.cb) || newHorizonsGovernors::canAppoint(town, *hero)))
			result.push_back(hero);
	return result;
}

std::string assignedTownName(const CGHeroInstance & hero)
{
	const auto * town = newHorizonsEstates::stewardedTown(hero);
	return town ? GAME->translator().translate(town->getNameTextID()) : std::string();
}

std::string goldText(int32_t gold)
{
	return gold >= 1000 ? std::to_string(gold / 1000) + "," + std::to_string(1000 + gold % 1000).substr(1)
		: std::to_string(gold);
}

bool coreStewardship()
{
	const auto heroes = GAME->interface()->cb->getHeroesInfo();
	return std::any_of(heroes.begin(), heroes.end(), [](const auto * hero)
	{
		return newHorizonsEstates::usesCoreStewardship(hero->getPerkState().getRules());
	});
}

// The list window's description is one centred line about 256 pixels wide, so
// it stays a short summary. Governor experience is in the administration window
// and the town portrait popup.
std::string stewardAssignmentSummary(bool governorRules)
{
	if(!governorRules)
		return coreStewardship() ? "+500 Gold daily, +1,000 with Stewardship." : "Adds 1,000 Gold daily.";
	return "Dawn service grants XP, Gold and research.";
}

void showStewards(ObjectInstanceID townID)
{
	const auto callback = GAME->interface()->cb;
	const auto * town = callback->getTown(townID);
	if(!town || town->getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
		return;
	const bool governorRules = newHorizonsGovernors::enabled(*callback);
	std::vector<ObjectInstanceID> candidates;
	std::vector<std::string> labels;
	if(newHorizonsEstates::townSteward(*town))
	{
		candidates.push_back(ObjectInstanceID::NONE);
		labels.push_back(governorRules ? "Relieve the current governor" : "Dismiss the current steward");
	}
	for(const auto * hero : eligibleStewards(*town))
	{
		candidates.push_back(hero->id);
		auto name = GAME->translator().translate(hero->getNameTextID())
			+ " (+" + goldText(newHorizonsEstates::stewardGold(*hero)) + ")";
		const auto assigned = assignedTownName(*hero);
		if(!assigned.empty())
			name += " — " + assigned;
		labels.push_back(std::move(name));
	}
	if(candidates.empty())
	{
		if(governorRules)
		{
			const auto interregnum = governorProjectUI::interregnumText(*town);
			if(!interregnum.empty())
			{
				GAME->interface()->showInfoDialog(interregnum);
				return;
			}
			const auto day = static_cast<uint32_t>(callback->getCalendar().getCurrentDay());
			std::string unavailable;
			for(const auto * hero : {town->getVisitingHero(), town->getGarrisonHero()})
				if(hero && hero->getOwner() == town->getOwner() && newHorizonsEstates::eligibleSteward(hero)
					&& !newHorizonsEstates::stewardedTown(*hero))
				{
					const auto ready = newHorizonsGovernors::heroAppointmentReadyDay(*hero);
					if(ready > day)
					{
						auto text = MetaString::createFromTextID("new-horizons.governors.appointment.heroReady");
						text.replaceTextID(hero->getNameTextID());
						text.replaceRawString(governorProjectUI::appointmentDate(*town, ready));
						if(!unavailable.empty())
							unavailable += "\n";
						unavailable += text.toString(&GAME->translator());
					}
				}
			GAME->interface()->showInfoDialog(unavailable.empty()
				? GAME->translator().translate("new-horizons.governors.appointment.bringHero") : unavailable);
			return;
		}
		GAME->interface()->showInfoDialog(coreStewardship() ? "You have no hero to appoint as steward."
			: "No active hero has Stewardship. Learn Stewardship to appoint a town steward.");
		return;
	}
	auto select = [callback, townID, candidates, governorRules](int index) {
		if(index < 0 || static_cast<size_t>(index) >= candidates.size())
			return;
		const auto selected = candidates[index];
		if(governorRules && selected == ObjectInstanceID::NONE)
		{
			GAME->interface()->showYesNoDialog("Relieve this governor?\n\nThe town and departing hero must wait "
				+ std::to_string(newHorizonsGovernors::appointmentInterregnumDays(*callback))
				+ " days before a new appointment. Unfinished work pauses; ordinary production continues.",
				[callback, townID, selected] { callback->assignTownSteward(townID, selected); }, nullptr);
		}
		else
			callback->assignTownSteward(townID, selected);
	};
	// The native list confirms once and closes before sending the request.
	// Income and assignment readbacks change only with the accepted state pack.
	auto icon = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_perk_steward"), 0);
	auto window = std::make_shared<CObjectListWindow>(labels, icon, governorRules ? "Town Governor" : "Town Steward",
		stewardAssignmentSummary(governorRules), std::move(select));
	const bool districtService = newHorizonsGovernors::projectTracksEnabled(*callback);
	window->onPopup = [candidates, governorRules, districtService](int index) {
		if(index < 0 || static_cast<size_t>(index) >= candidates.size())
			return;
		const auto * hero = candidates[index] == ObjectInstanceID::NONE ? nullptr
			: GAME->interface()->cb->getHero(candidates[index]);
		if(governorRules)
		{
			CRClickPopup::createAndPush(hero ? GAME->translator().translate(hero->getNameTextID())
				+ " governs one owned town. " + (districtService
					? "At dawn within the assigned jurisdiction, the governor advances eligible projects and earns administrative XP, town benefits and "
					: "Dawn service while visiting or garrisoned grants administrative XP, town benefits and ")
				+ goldText(newHorizonsEstates::stewardGold(*hero)) + " additional Gold. Travel remains free."
				: "Relieve this town's governor. Research pauses until a governor resumes service.");
			return;
		}
		const auto help = hero ? GAME->translator().translate(hero->getNameTextID())
			+ " administers one owned town from any location. Appointing this hero replaces their previous assignment. "
			  "Movement, exploration and combat remain available. The town earns "
			+ goldText(newHorizonsEstates::stewardGold(*hero)) + " additional Gold at the next daily income."
			: "Dismiss this town's steward. Future daily income no longer receives the Stewardship bonus.";
		CRClickPopup::createAndPush(help);
	};
	ENGINE->windows().pushWindow(window);
}
}

namespace townEstateUI
{
void showAdministration(const CGTownInstance & town)
{
	if(town.getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn
		|| !newHorizonsEstates::stewardsAvailable(*town.cb))
		return;
	if(newHorizonsGovernors::projectsEnabled(*town.cb))
		ENGINE->windows().createAndPushWindow<CGovernorProjectWindow>(town.id, [id = town.id] { showStewards(id); });
	else
		showStewards(town.id);
}

std::shared_ptr<CIntObject> createGovernorAccess(const CGTownInstance & town, const Rect & area)
{
	// A match whose stewards are governor-only has no office without Governors.
	if(!newHorizonsEstates::stewardsAvailable(*town.cb))
		return nullptr;
	return std::make_shared<TownGovernorAccess>(town, area);
}

std::string incomeHelp(const CGTownInstance & town)
{
	using newHorizonsGovernors::TownIncomeSource;
	const auto income = newHorizonsGovernors::townIncomeBreakdown(town);
	const auto amounts = [](const ResourceSet & values, bool showSign)
	{
		std::string text;
		for(const auto resource : LIBRARY->resourceTypeHandler->getAllObjects())
		{
			const auto amount = values[resource];
			if(amount == 0)
				continue;
			if(!text.empty())
				text += ", ";
			if(showSign && amount > 0)
				text += "+";
			text += std::to_string(amount) + " " + resource.toResource()->getNameTranslated();
		}
		return text;
	};
	const auto sourceName = [&town](const auto & row) -> std::string
	{
		switch(row.source)
		{
		case TownIncomeSource::BUILDING: return town.getTown()->buildings.at(row.building)->getNameTranslated();
		case TownIncomeSource::STEWARDSHIP: return "Stewardship";
		case TownIncomeSource::GOVERNOR: return "Governor";
		case TownIncomeSource::STEWARD: return "Steward";
		case TownIncomeSource::PASTURES: return "Pastures";
		case TownIncomeSource::FISHERY: return "Fishery";
		case TownIncomeSource::TAX_REFORM: return "Tax Reform";
		case TownIncomeSource::TOWN_BONUS: return "Town bonuses";
		case TownIncomeSource::BRIMSTONE: return "Brimstone Stormclouds";
		case TownIncomeSource::SPECIALIZATION: return newHorizonsTowns::specialization(town)->name;
		case TownIncomeSource::HANDICAP: return "Income handicap";
		}
		return {};
	};
	auto details = (income.total.empty() ? "0 " + GameResID(EGameResID::GOLD).toResource()->getNameTranslated()
		: amounts(income.total, false)) + " per day.";
	if(!income.rows.empty())
		details += "\n";
	for(const auto & row : income.rows)
		details += "\n" + sourceName(row) + " — " + amounts(row.amount, true);
	if(const auto specialty = newHorizonsTowns::specialization(town))
	{
		if(specialty->weeklyResource > 0 && specialty->resource.hasValue())
			details += "\n" + specialty->name + " — +" + std::to_string(specialty->weeklyResource) + " "
				+ specialty->resource.toResource()->getNameTranslated() + " / week (day 1)";
		else if(specialty->requiresResourceSilo && !specialty->resourceSiloBuilt && specialty->dailyResource > 0)
			details += "\n" + specialty->name + " — +" + std::to_string(specialty->dailyResource) + " "
				+ specialty->resource.toResource()->getNameTranslated() + " / day (requires Resource Silo)";
	}
	return CInfoWindow::genText("Daily town income", details + "\n\nClick to open the Marketplace.");
}

std::string capitolHelp(const CGTownInstance & town, bool blocked)
{
	const auto * player = town.cb->getPlayerState(town.getOwner());
	if(!player)
		return {};
	const auto towns = player->getTowns();
	const auto count = std::count_if(towns.begin(), towns.end(), [](const auto * ownedTown) {
		return ownedTown->hasBuilt(BuildingID::CAPITOL);
	});
	return std::string(blocked ? "The kingdom's Capitol construction limit has been reached.\n" : "")
		+ "Capitols: " + std::to_string(count) + "/" + std::to_string(newHorizonsEstates::capitolLimit(*player)) + "."
		+ (newHorizonsEstates::capitolLimit(*player) == 2 ? " Decentralization allows two Capitols." : "");
}

std::string constructionHelp(const CGTownInstance & town)
{
	std::string help;
	for(const auto * hero : {town.getVisitingHero(), town.getGarrisonHero()})
		if(hero && hero->getOwner() == town.getOwner()
			&& newHorizonsEstates::hasRevisedPerk(hero, "new-horizons:estates.architect"))
		{
			help += "\n\nArchitect: the shown Gold, Wood and Ore costs include a 20% discount, rounded up. Other resources are unchanged.";
			break;
		}
	if(const auto specialty = newHorizonsTowns::specialization(town);
		specialty && specialty->constructionDiscountPercent > 0)
		help += "\n\n" + specialty->name + ": the shown Gold cost includes a "
			+ std::to_string(specialty->constructionDiscountPercent) + "% discount.";
	return help;
}

}

void CCastleBuildings::enterAnyMarket()
{
	if(town->hasBuilt(BuildingID::MARKETPLACE))
	{
		ENGINE->windows().createAndPushWindow<CMarketWindow>(town, nullptr, nullptr, EMarketMode::RESOURCE_RESOURCE);
		return;
	}

	std::vector<const CGTownInstance*> towns = GAME->interface()->cb->getTownsInfo(true);
	for(auto & town : towns)
	{
		if(town->hasBuilt(BuildingID::MARKETPLACE))
		{
			ENGINE->windows().createAndPushWindow<CMarketWindow>(town, nullptr, nullptr, EMarketMode::RESOURCE_RESOURCE);
			return;
		}
	}
	GAME->interface()->showInfoDialog(LIBRARY->generaltexth->translate("vcmi.adventureMap.noTownWithMarket"));
}

void CCastleInterface::refreshIncome()
{
	if(income)
		income->setText(std::to_string(town->dailyIncome()[EGameResID::GOLD]));
	redraw();
}
