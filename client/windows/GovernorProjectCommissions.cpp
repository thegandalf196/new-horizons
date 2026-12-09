/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectUI.h"
#include "GovernorProjectPicker.h"
#include "GovernorProjectEffects.h"
#include "../../lib/mapObjects/GovernorFactionProjects.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"
#include "InfoWindows.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/CComponent.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/ConditionalWait.h"
#include "../../lib/battle/SiegeInfo.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/texts/MetaString.h"

#include <memory>
#include <optional>
#include <utility>

namespace governorProjectUI
{
using namespace newHorizonsGovernors;

std::string workText(int64_t work)
{
	return std::to_string(work / WORK_SCALE) + "." + std::to_string((work % WORK_SCALE) / 10);
}

std::string rateText(const CGTownInstance & town, ProjectType type, SpellID spell)
{
	const auto * hero = newHorizonsEstates::townSteward(town);
	if(!hero)
		return "Appoint a governor to calculate the work rate.";
	const auto rate = workRate(*hero, type, spell);
	return "Work per eligible dawn: " + workText(rate.total) + "\nBase " + workText(rate.base)
		+ ", Skill " + workText(rate.skill) + ", attributes " + workText(rate.attributes)
		+ ", perks " + workText(rate.perks) + ".";
}

struct Choice
{
	ProjectType type;
	ObjectInstanceID target;
	SpellID spell = SpellID::NONE;
	std::vector<int3> targetTiles{};
	ProjectFocus focus = ProjectFocus::NONE;
};

std::string choiceName(const Choice & choice)
{
	ProjectState project;
	project.type = choice.type;
	project.target = choice.target;
	project.spell = choice.spell;
	auto name = governorProjectUI::projectName(project);
	if(choice.type == ProjectType::MINE || choice.type == ProjectType::DWELLING
		|| choice.type == ProjectType::MINE_GUARDS || choice.type == ProjectType::GUARD_PROGRAM)
		if(const auto * object = GAME->interface()->cb->getObj(choice.target, false))
			name += " — " + object->getObjectName().toString(&GAME->translator());
	return name;
}

std::string romanStep(int level)
{
	switch(level)
	{
		case 0: return "I";
		case 1: return "II";
		case 2: return "III";
		case 3: return "IV";
		case 4: return "V";
		default: return std::to_string(level + 1);
	}
}

std::string targetDescription(ProjectType type, int level, int guardQuota)
{
	if(type == ProjectType::JURISDICTION)
		return "Expansion step " + romanStep(level - 1);
	if(spellProjectType(type))
		return "Spell level " + std::to_string(level);
	if(type == ProjectType::MINE_GUARDS)
		return guardQuota > 0 ? "Protected Rogue quota: " + std::to_string(guardQuota) : "Replenish protected mine guards";
	if(type == ProjectType::MINE || type == ProjectType::DWELLING || type == ProjectType::FORTIFICATIONS)
		return "Development " + romanStep(level);
	if(type == ProjectType::SALT_THE_EARTH || type == ProjectType::LAND_RECLAMATION)
		return "Land order at program rank " + romanStep(level - 1);
	if(type == ProjectType::CHANGE_POND_FOCUS || type == ProjectType::CHANGE_LIBRARY_FOCUS)
		return "Retune program " + romanStep(level - 1);
	return "Rank " + romanStep(level - 1);
}

std::string projectRankBadge(ProjectType type, int level)
{
	switch(type)
	{
		case ProjectType::NONE:
		case ProjectType::SPELL_RESEARCH:
		case ProjectType::SCRIPTORIUM:
		case ProjectType::MINE_GUARDS:
		case ProjectType::SALT_THE_EARTH:
		case ProjectType::LAND_RECLAMATION:
		case ProjectType::CHANGE_POND_FOCUS:
		case ProjectType::CHANGE_LIBRARY_FOCUS:
			return {};
		case ProjectType::MINE:
		case ProjectType::DWELLING:
		case ProjectType::FORTIFICATIONS:
			return romanStep(level);
		default:
			return romanStep(level - 1);
	}
}

ProjectPickerEntry choicePickerEntry(const CGTownInstance & town, const Choice & choice, const ProjectQuote & quote)
{
	ProjectState project;
	project.type = choice.type;
	project.spell = choice.spell;
	const auto * targetObj = GAME->interface()->cb->getObj(choice.target, false);
	const auto rate = workPerDawn(town, choice.type, choice.spell);
	const int days = rate > 0 ? static_cast<int>((quote.requiredWork + rate - 1) / rate) : 0;
	ProjectPickerEntry entry{choice.type, projectName(project), {}, projectRankBadge(choice.type, quote.targetLevel),
		shortProjectEffect(choice.type, quote, targetObj),
		shortResourceRate(choice.type, quote, targetObj), quote.cost, days};
	switch(choice.type)
	{
		case ProjectType::MINE:
		case ProjectType::DWELLING:
		case ProjectType::MINE_GUARDS:
		case ProjectType::GUARD_PROGRAM:
			if(targetObj)
				entry.detail = targetObj->getObjectName().toString(&GAME->translator());
			break;
		case ProjectType::SPELL_RESEARCH:
		case ProjectType::SCRIPTORIUM:
			entry.title = choice.spell.toSpell()->getNameTranslated();
			entry.effect = targetDescription(choice.type, quote.targetLevel);
			entry.resourceRate.reset();
			break;
		case ProjectType::SALT_THE_EARTH:
		case ProjectType::LAND_RECLAMATION:
			entry.detail = std::to_string(quote.eligibleTiles)
				+ (quote.eligibleTiles == 1 ? " eligible tile" : " eligible tiles");
			break;
		default:
			break;
	}
	return entry;
}

std::string mineIncomeText(const CGMine & mine, int64_t quantity)
{
	return std::to_string(quantity) + " " + mine.producedResource.toResource()->getNameTranslated() + "/day";
}

std::string projectedMineIncomeText(const CGMine & mine, const ProjectQuote & quote)
{
	const auto projected = mineIncomeWithAdditionalOutput(mine, quote.dailyIncomeIncrease[mine.producedResource]);
	return "After upgrade: " + mineIncomeText(mine, projected[mine.producedResource]);
}

std::string effectText(const CGTownInstance & town, const Choice & choice, const ProjectQuote & quote)
{
	if(!quote.effectDescription.empty())
		return quote.effectDescription;
	switch(choice.type)
	{
		case ProjectType::JURISDICTION:
			return "Reach: +" + std::to_string(quote.jurisdictionRadiusIncrease)
				+ " tile radius at completion. Claims only unclaimed tiles in the new reach; existing jurisdictions and holding ownership stay unchanged.";
		case ProjectType::MINE:
			if(const auto * mine = dynamic_cast<const CGMine *>(GAME->interface()->cb->getObj(choice.target, false));
				mine && mine->getOwner().isValidPlayer() && mine->getOwner() == GAME->interface()->playerID)
				return "Current production: " + mineIncomeText(*mine, mine->dailyIncome()[mine->producedResource])
					+ "\n" + projectedMineIncomeText(*mine, quote) + "\nStarts with the income dawn after completion.";
			return {};
		case ProjectType::DWELLING:
		{
			std::string text;
			for(const auto & [creature, growth] : quote.weeklyGrowthIncrease)
			{
				if(!text.empty())
					text += "\n";
				text += "Base weekly growth: +" + std::to_string(growth) + " "
					+ creature.toCreature()->getNamePluralTranslated() + " (before growth scaling).";
			}
			if(quote.targetLevel >= 2)
				text += "\nDevelopment III also permits paid recruitment from this town using this dwelling's shared stock.";
			return text + "\nGrowth starts at the first new week after completion. Current stock is unchanged; troops still require normal recruitment and payment.";
		}
		case ProjectType::FORTIFICATIONS:
		{
			const auto bonus = fortificationHitPointsBonus(town);
			const auto wall = SiegeInfo::maximumStructuralHP(EWallPart::BOTTOM_WALL) + bonus;
			const auto gate = SiegeInfo::maximumStructuralHP(EWallPart::GATE) + bonus;
			return "Existing wall sections: " + std::to_string(wall) + " -> " + std::to_string(wall + quote.fortificationHpIncrease)
				+ " HP each. Gate: " + std::to_string(gate) + " -> " + std::to_string(gate + quote.fortificationHpIncrease)
				+ " HP. Applies in sieges begun after completion; towers are unchanged. Creates no new walls or gate.";
		}
		case ProjectType::MINE_GUARDS:
			return governorProjectUI::mineGuardEffect(choice.target, quote.nextCapacity, quote.mineGuardsIncrease);
		case ProjectType::SPELL_RESEARCH:
			return "At completion, adds " + choice.spell.toSpell()->getNameTranslated()
				+ " to this town's learning list without replacing a spell. Eligible visiting and garrisoned heroes learn it immediately; later visitors can learn it normally. Spellbook and learning requirements still apply.";
		default:
			return {};
	}
}

std::string quoteText(const CGTownInstance & town, const Choice & choice, const ProjectQuote & quote)
{
	const auto rate = workPerDawn(town, choice.type, choice.spell);
	const auto dawns = rate > 0 ? (quote.requiredWork + rate - 1) / rate : 0;
	const auto dawnService = projectTracksEnabled(*town.cb)
		? "At dawn within the assigned jurisdiction, the governor advances eligible work, earns administrative XP and grants governor benefits."
		: "Work and regional services require the governor inside the jurisdiction. Administrative XP and resident Skill services require town residence.";
	return choiceName(choice) + "\nTarget: " + targetDescription(choice.type, quote.targetLevel, quote.nextCapacity)
		+ (choice.type == ProjectType::SALT_THE_EARTH || choice.type == ProjectType::LAND_RECLAMATION
			? "\nAutomatically treats " + std::to_string(quote.eligibleTiles)
				+ (quote.eligibleTiles == 1 ? " eligible tile." : " eligible tiles.") : "")
		+ (quote.focusChoices.size() > 1 ? "\nFocus " + projectFocusText(choice.focus) : "")
		+ "\n\n" + effectText(town, choice, quote) + "\n\nCost paid now: " + governorProjectUI::costText(quote.cost) + "\nRequired work: " + workText(quote.requiredWork)
		+ "\n" + (rate > 0 ? "Estimated eligible dawns: " + std::to_string(dawns) : "No governor work rate available.")
		+ "\n\n" + rateText(town, choice.type, choice.spell)
		+ "\n\n" + dawnService;
}

std::vector<Choice> categoryChoices(const CGTownInstance & town, ProjectCategory category)
{
	const auto callback = GAME->interface()->cb;
	std::optional<decltype(callback->getMyObjects())> ownedHoldings;
	std::vector<Choice> choices;
	for(const auto & listing : projectListings())
	{
		if(listing.category != category)
			continue;
		switch(listing.target)
		{
			case ProjectTarget::TOWN:
				choices.push_back({listing.type, town.id});
				break;
			case ProjectTarget::HOLDING:
				if(!ownedHoldings)
					ownedHoldings = callback->getMyObjects();
				for(const auto * holding : *ownedHoldings)
					choices.push_back({listing.type, holding->id});
				break;
			case ProjectTarget::SPELL:
				for(const auto spell : listing.type == ProjectType::SCRIPTORIUM
					? newHorizonsGovernors::scriptoriumCandidates(town) : newHorizonsGovernors::candidates(town))
					choices.push_back({listing.type, town.id, spell});
				break;
		}
	}
	return choices;
}

void showChoices(const CGTownInstance & town, ProjectCategory category, std::function<void()> back)
{
	const auto callback = GAME->interface()->cb;
	const auto townId = town.id;
	if(town.getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
		return;
	if(!callback->getGovernorProject(townId).empty() || !newHorizonsEstates::townSteward(town))
	{
		GAME->interface()->showInfoDialog("Appoint a governor and finish the current project before commissioning another.");
		return;
	}
	auto legal = std::make_shared<std::vector<Choice>>();
	std::vector<ProjectPickerEntry> entries;
	for(const auto & choice : categoryChoices(town, category))
		if(const auto quote = projectQuote(town, choice.type, choice.target, choice.spell, choice.targetTiles, choice.focus))
		{
			legal->push_back(choice);
			entries.push_back(choicePickerEntry(town, choice, *quote));
		}

	auto select = [townId, legal](size_t index)
	{
		if(index >= legal->size())
			return;
		const auto & choice = (*legal)[index];
		ProjectState project;
		project.type = choice.type;
		project.target = choice.target;
		project.spell = choice.spell;
		project.targetTiles = choice.targetTiles;
		project.focus = choice.focus;
		confirmProject(townId, project);
	};
	auto help = [townId, legal](size_t index)
	{
		if(index >= legal->size())
			return;
		const auto & choice = (*legal)[index];
		const auto * town = GAME->interface()->cb->getTown(townId);
		if(town && town->getOwner() == GAME->interface()->playerID)
			if(const auto quote = projectQuote(*town, choice.type, choice.target, choice.spell, choice.targetTiles, choice.focus))
				CRClickPopup::createAndPush(quoteText(*town, choice, *quote));
	};
	showProjectPicker(category, std::move(entries), std::move(select), std::move(help), std::move(back));
}

void showDevelopmentCommissions(ObjectInstanceID townId)
{
	const auto * town = GAME->interface()->cb->getTown(townId);
	if(!town || town->getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
		return;

	showProjectCategories([townId](ProjectCategory category) {
		if(const auto * currentTown = GAME->interface()->cb->getTown(townId))
			showChoices(*currentTown, category, [townId] { showDevelopmentCommissions(townId); });
	});
}

std::string projectName(const newHorizonsGovernors::ProjectState & project)
{
	using newHorizonsGovernors::ProjectType;
	switch(project.type)
	{
		case ProjectType::JURISDICTION: return "Expand Jurisdiction";
		case ProjectType::MINE: return "Develop Mine";
		case ProjectType::DWELLING: return "Develop Dwelling";
		case ProjectType::FORTIFICATIONS: return "Strengthen Fortifications";
		case ProjectType::MINE_GUARDS: return "Hire Mine Guards";
		case ProjectType::SPELL_RESEARCH: return "Research " + project.spell.toSpell()->getNameTranslated();
		case ProjectType::RESEARCH_PROGRAM: return "Mage Guild Research";
		case ProjectType::GUARD_PROGRAM: return "Mine Guard Program";
		case ProjectType::PASTURES: return "Expand Pastures";
		case ProjectType::FISHERY: return "Work the Fishery";
		case ProjectType::CISTERNS: return "Dig Cisterns";
		case ProjectType::FOUNDRY: return "Foundry";
		case ProjectType::DESERT_WAYSTATIONS: return "Desert Waystations";
		case ProjectType::STONE_QUARRY: return "Cut a Stone Quarry";
		case ProjectType::SNOW_ROADS: return "Mark the Snow Roads";
		case ProjectType::SALT_THE_EARTH: return "Salt the Earth";
		case ProjectType::LAND_RECLAMATION: return "Reclaim the Land";
		case ProjectType::SALTING_PROGRAM: return "Salt the Earth Program";
		case ProjectType::RECLAMATION_PROGRAM: return "Land Reclamation Program";
		case ProjectType::RELAY_STABLES: return "Relay Stables";
		case ProjectType::LIBRARY_OBSERVATORY: return "Library Observatory";
		case ProjectType::MYSTIC_POND: return "Tend the Mystic Pond";
		case ProjectType::DEEP_PORTAL: return "Deep Portal";
		case ProjectType::GATE_RELAY: return "Gate Relay";
		case ProjectType::VISITING_FELLOWS: return "Visiting Fellows";
		case ProjectType::ARCANE_RESERVOIR: return "Arcane Reservoir";
		case ProjectType::STORMCLOUDS: return "Brimstone Stormclouds";
		case ProjectType::MESS_HALL: return "Provision the Mess Hall";
		case ProjectType::CAPTAINS_QUARTERS: return "Captain's Quarters";
		case ProjectType::CHANGE_POND_FOCUS: return "Direct the Mystic Pond";
		case ProjectType::CHANGE_LIBRARY_FOCUS: return "Refocus the Observatory";
		case ProjectType::TAX_REFORM: return "Tax Reform";
		case ProjectType::PUBLIC_WORKS: return "Public Works";
		case ProjectType::COMMODITY_EXCHANGE: return "Commodity Exchange";
		case ProjectType::FORESTRY: return "Forestry";
		case ProjectType::ARMORY_DRILLS: return "Armory Drills";
		case ProjectType::SCRIPTORIUM:
			return project.spell.hasValue() ? "Copy " + project.spell.toSpell()->getNameTranslated() : "Scriptorium";
		case ProjectType::OSSUARY_RITES: return "Ossuary Rites";
		case ProjectType::POST_HORSES: return "Post Horses";
		case ProjectType::ROYAL_STABLES: return "Royal Stables";
		case ProjectType::FOUNTAIN_PILGRIMAGE: return "Fountain Pilgrimage";
		case ProjectType::FIRE_ADEPTS: return "Order of Fire Adepts";
		case ProjectType::INFERNAL_PACT: return "Infernal Pact";
		case ProjectType::AMPLIFIER_ATTUNEMENT: return "Amplifier Attunement";
		case ProjectType::PORTAL_ATTUNEMENT: return "Portal Attunement";
		case ProjectType::WAR_SEMINARS: return "War Seminars";
		case ProjectType::BALLISTA_CREWS: return "Ballista Crews";
		case ProjectType::BLOOD_RITES: return "Blood Rites";
		case ProjectType::PHOENIX_ROOKERY: return "Phoenix Rookery";
		default: return "No project";
	}
}

std::string projectTitle(const ProjectState & project)
{
	return choiceName({project.type, project.target, project.spell, project.targetTiles, project.focus});
}

std::string projectEffect(const CGTownInstance & town, const ProjectState & project, const ProjectQuote & quote)
{
	return effectText(town, {project.type, project.target, project.spell, project.targetTiles, project.focus}, quote);
}

namespace
{
class CommissionConfirmWindow final : public CInfoWindow
{
	std::string fullDetails;
public:
	CommissionConfirmWindow(const std::string & summary, PlayerColor player,
		const TCompsInfo & comps, const TButtonsInfo & btns, std::string fullDetails)
		: CInfoWindow(summary, player, comps, btns), fullDetails(std::move(fullDetails))
	{
		addUsedEvents(SHOW_POPUP);
	}
	void showPopupWindow(const Point &) override
	{
		CRClickPopup::createAndPush(fullDetails);
	}
};

std::string confirmSummaryText(const CGTownInstance & town, const Choice & choice, const ProjectQuote & quote)
{
	const auto rate = workPerDawn(town, choice.type, choice.spell);
	const auto dawns = rate > 0 ? (quote.requiredWork + rate - 1) / rate : 0;
	std::string text = choiceName(choice) + "\n" + targetDescription(choice.type, quote.targetLevel, quote.nextCapacity);
	if(quote.focusChoices.size() > 1)
		text += "\nFocus: " + projectFocusText(choice.focus);
	const auto effect = effectText(town, choice, quote);
	if(!effect.empty())
		text += "\n\n" + effect;
	text += "\n\n" + (rate > 0
		? "Estimated time: " + std::to_string(dawns) + (dawns == 1 ? " day" : " days")
		: std::string("No governor work rate available."));
	text += "\nRight-click for full work-rate details.";
	return text;
}
}

void confirmQuotedProject(ObjectInstanceID townId, const ProjectState & project)
{
	const auto callback = GAME->interface()->cb;
	const auto * town = callback->getTown(townId);
	if(!town || town->getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
		return;
	const Choice choice{project.type, project.target, project.spell, project.targetTiles, project.focus};
	const auto quote = projectQuote(*town, choice.type, choice.target, choice.spell, choice.targetTiles, choice.focus);
	if(!quote || !callback->getGovernorProject(townId).empty())
	{
		GAME->interface()->showInfoDialog("This commission is no longer available. Review its targets again.");
		return;
	}
	if(!callback->getResourceAmount().canAfford(quote->cost))
	{
		GAME->interface()->showInfoDialog("The kingdom cannot afford this commission.\n\n" + costText(quote->cost));
		return;
	}
	CInfoWindow::TCompsInfo comps;
	for(ResourceSet::nziterator res(quote->cost); res.valid(); res++)
		comps.push_back(std::make_shared<CComponent>(ComponentType::RESOURCE, res->resType, res->resVal, CComponent::small));

	CInfoWindow::TButtonsInfo buttons;
	buttons.emplace_back(AnimationPath::builtin("IOKAY.DEF"), [callback, townId, choice]
	{
		const auto * currentTown = callback->getTown(townId);
		if(currentTown && currentTown->getOwner() == GAME->interface()->playerID && GAME->interface()->makingTurn)
			callback->commissionGovernorProject(townId, choice.type, choice.target, choice.spell, choice.targetTiles, choice.focus);
	});
	buttons.emplace_back(AnimationPath::builtin("ICANCEL.DEF"), nullptr);

	GAME->interface()->waitWhileDialog();
	GAME->interface()->showingDialog->setBusy();
	ENGINE->windows().pushWindow(std::make_shared<CommissionConfirmWindow>(
		confirmSummaryText(*town, choice, *quote), GAME->interface()->playerID,
		comps, buttons, quoteText(*town, choice, *quote)));
}

void confirmProject(ObjectInstanceID townId, const ProjectState & project)
{
	const auto * town = GAME->interface()->cb->getTown(townId);
	if(!town || town->getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
		return;
	const auto quote = projectQuote(*town, project.type, project.target, project.spell, project.targetTiles, project.focus);
	if(quote && quote->focusChoices.size() > 1)
		chooseProjectFocus(townId, project, quote->focusChoices, [townId](const ProjectState & focused)
		{
			confirmQuotedProject(townId, focused);
		});
	else
		confirmQuotedProject(townId, project);
}

void showResearchCommissions(const CGTownInstance & town)
{
	showChoices(town, ProjectCategory::MAGIC, {});
}
}
