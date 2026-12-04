/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectUI.h"
#include "../../lib/mapObjects/GovernorFactionProjects.h"
#include "GovernorResearchUI.h"
#include "CCastleInterface.h"
#include "GUIClasses.h"
#include "InfoWindows.h"
#include "../ClientNetPackVisitors.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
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
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/networkPacks/GovernorProjectPacks.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/texts/MetaString.h"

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
	std::vector<int3> targetTiles;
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
	if(type == ProjectType::SPELL_RESEARCH)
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

std::string choiceRowLabel(const Choice & choice, const ProjectQuote & quote)
{
	if(choice.type == ProjectType::MINE || choice.type == ProjectType::DWELLING)
		if(const auto * object = GAME->interface()->cb->getObj(choice.target, false))
			return object->getObjectName().toString(&GAME->translator()) + " " + romanStep(quote.targetLevel);
	if(choice.type == ProjectType::MINE_GUARDS)
		if(const auto * object = GAME->interface()->cb->getObj(choice.target, false))
			return "Guards: " + object->getObjectName().toString(&GAME->translator());
	if(choice.type == ProjectType::FORTIFICATIONS)
		return "Fortifications " + romanStep(quote.targetLevel);
	if(choice.type == ProjectType::JURISDICTION)
		return "Expand Jurisdiction " + romanStep(quote.targetLevel - 1);
	if(choice.type == ProjectType::SPELL_RESEARCH)
		return choice.spell.toSpell()->getNameTranslated();
	if(choice.type == ProjectType::SALT_THE_EARTH || choice.type == ProjectType::LAND_RECLAMATION)
		return choiceName(choice) + " (" + std::to_string(quote.eligibleTiles) + " tiles)";
	return choiceName(choice) + " " + romanStep(quote.targetLevel - 1);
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

std::shared_ptr<IImage> projectIcon(ProjectType type)
{
	const char * portrait = nullptr;
	switch(type)
	{
		case ProjectType::PASTURES:
		case ProjectType::DESERT_WAYSTATIONS:
		case ProjectType::RELAY_STABLES: portrait = "BoCsCv2S.pcx"; break;
		case ProjectType::FISHERY: portrait = "BoCsDock.pcx"; break;
		case ProjectType::CHANGE_LIBRARY_FOCUS:
		case ProjectType::LIBRARY_OBSERVATORY: portrait = "BoTGldL.pcx"; break;
		case ProjectType::ARCANE_RESERVOIR: portrait = "BoTGldW.pcx"; break;
		case ProjectType::CHANGE_POND_FOCUS:
		case ProjectType::MYSTIC_POND: portrait = "BoRGar1.pcx"; break;
		case ProjectType::DEEP_PORTAL: portrait = "BoDPort.pcx"; break;
		case ProjectType::GATE_RELAY: portrait = "BoICasG.pcx"; break;
		case ProjectType::STORMCLOUDS: portrait = "BoICasB.pcx"; break;
		case ProjectType::VISITING_FELLOWS: portrait = "BoEUniv.pcx"; break;
		case ProjectType::MESS_HALL: portrait = "BoSGob1H.pcx"; break;
		case ProjectType::CAPTAINS_QUARTERS: portrait = "BoFGno1H.pcx"; break;
		default: break;
	}
	if(portrait)
	{
		auto image = ENGINE->renderHandler().loadImage(ImagePath::builtin(portrait), EImageBlitMode::COLORKEY);
		if(image)
			image->scaleTo(Point(20, 22), EScalingAlgorithm::NEAREST);
		return image;
	}
	const char * animation = nullptr;
	int frame = 0;
	switch(type)
	{
		case ProjectType::STONE_QUARRY: animation = "RESOURCE"; frame = 2; break;
		case ProjectType::SALT_THE_EARTH:
		case ProjectType::SALTING_PROGRAM: animation = "DIRTTL"; frame = 21; break;
		case ProjectType::LAND_RECLAMATION:
		case ProjectType::RECLAMATION_PROGRAM: animation = "GRASTL"; frame = 49; break;
		case ProjectType::CISTERNS: animation = "AVXwelg0"; break;
		case ProjectType::SNOW_ROADS: animation = "COBBRD"; frame = 12; break;
		default: break;
	}
	if(animation)
	{
		auto image = ENGINE->renderHandler().loadImage(AnimationPath::builtin(animation), frame, 0, EImageBlitMode::COLORKEY);
		if(image)
			image->scaleTo(Point(22, 22), EScalingAlgorithm::NEAREST);
		return image;
	}
	if(type == ProjectType::RESEARCH_PROGRAM)
		type = ProjectType::SPELL_RESEARCH;
	if(type == ProjectType::GUARD_PROGRAM)
		type = ProjectType::MINE_GUARDS;
	static const std::array<const char *, 7> names = {"", "jurisdiction", "mine", "dwelling", "fortifications", "research", "mine-guards"};
	const auto index = static_cast<size_t>(type);
	if(index >= names.size())
		return {};
	const auto path = ImagePath::builtin("GovernorProjectIcons/" + std::string(names[index]) + ".png");
	if(!CResourceHandler::get()->existsResource(path.addPrefix("DATA/")))
		return {};
	return ENGINE->renderHandler().loadImage(path, EImageBlitMode::COLORKEY);
}

void showChoices(ObjectInstanceID townId, std::vector<Choice> choices)
{
	const auto callback = GAME->interface()->cb;
	const auto * town = callback->getTown(townId);
	if(!town || town->getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
		return;
	if(!callback->getGovernorProject(townId).empty() || !newHorizonsEstates::townSteward(*town))
	{
		GAME->interface()->showInfoDialog("Appoint a governor and finish the current project before commissioning another.");
		return;
	}
	std::vector<Choice> legal;
	std::vector<std::string> labels;
	std::vector<std::shared_ptr<IImage>> images;
	std::map<ProjectType, std::shared_ptr<IImage>> icons;
	const auto font = ENGINE->renderHandler().loadFont(FONT_SMALL);
	for(const auto & choice : choices)
		if(const auto quote = projectQuote(*town, choice.type, choice.target, choice.spell, choice.targetTiles, choice.focus))
		{
			legal.push_back(choice);
			labels.push_back(choiceRowLabel(choice, *quote));
			if(!icons.contains(choice.type))
				icons[choice.type] = projectIcon(choice.type);
			// Centered text must leave the native22px icon clear at the left.
			images.push_back(font->getStringWidth(labels.back()) <= 208 ? icons[choice.type] : nullptr);
		}
	if(legal.empty())
	{
		GAME->interface()->showInfoDialog("No eligible projects are available for this town.");
		return;
	}
	auto select = [townId, legal](int index)
	{
		if(index < 0 || static_cast<size_t>(index) >= legal.size())
			return;
		const auto callback = GAME->interface()->cb;
		const auto * town = callback->getTown(townId);
		if(!town || town->getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
			return;
		const auto & choice = legal[index];
		ProjectState project;
		project.type = choice.type;
		project.target = choice.target;
		project.spell = choice.spell;
		project.targetTiles = choice.targetTiles;
		project.focus = choice.focus;
		confirmProject(townId, project);
	};
	auto window = std::make_shared<CObjectListWindow>(labels, nullptr, "Governor Projects",
		"Right-click for effects.", select, 0, images);
	window->onPopup = [townId, legal](int index)
	{
		if(index < 0 || static_cast<size_t>(index) >= legal.size())
			return;
		const auto * town = GAME->interface()->cb->getTown(townId);
		if(town && town->getOwner() == GAME->interface()->playerID)
			if(const auto quote = projectQuote(*town, legal[index].type, legal[index].target, legal[index].spell, legal[index].targetTiles, legal[index].focus))
				CRClickPopup::createAndPush(quoteText(*town, legal[index], *quote));
	};
	ENGINE->windows().pushWindow(window);
}

void showDevelopmentCommissions(ObjectInstanceID townId)
{
	const auto * town = GAME->interface()->cb->getTown(townId);
	if(!town)
		return;
	const std::vector<std::string> categories = {
		"Mines and dwellings", "Town works and research", "Regional economy",
		"Faction buildings", "Salt or reclaim land"
	};
	auto select = [townId](int category)
	{
		std::vector<Choice> choices;
		if(category == 0)
		{
			for(const auto * object : GAME->interface()->cb->getMyObjects())
				for(const auto type : {ProjectType::MINE, ProjectType::MINE_GUARDS,
					ProjectType::GUARD_PROGRAM, ProjectType::DWELLING})
					choices.push_back({type, object->id});
		}
		else if(category == 1)
		{
			for(const auto type : {ProjectType::JURISDICTION, ProjectType::FORTIFICATIONS,
				ProjectType::RESEARCH_PROGRAM})
				choices.push_back({type, townId});
		}
		else if(category == 2)
		{
			for(const auto type : {ProjectType::PASTURES, ProjectType::FISHERY, ProjectType::CISTERNS,
				ProjectType::DESERT_WAYSTATIONS, ProjectType::STONE_QUARRY, ProjectType::SNOW_ROADS,
				ProjectType::SALTING_PROGRAM, ProjectType::RECLAMATION_PROGRAM})
				choices.push_back({type, townId});
		}
		else if(category == 3)
		{
			for(const auto type : {ProjectType::RELAY_STABLES, ProjectType::LIBRARY_OBSERVATORY,
				ProjectType::MYSTIC_POND, ProjectType::DEEP_PORTAL, ProjectType::GATE_RELAY,
				ProjectType::VISITING_FELLOWS, ProjectType::ARCANE_RESERVOIR, ProjectType::STORMCLOUDS,
				ProjectType::MESS_HALL, ProjectType::CAPTAINS_QUARTERS,
				ProjectType::CHANGE_POND_FOCUS, ProjectType::CHANGE_LIBRARY_FOCUS})
				choices.push_back({type, townId});
		}
		else if(category == 4)
		{
			choices.push_back({ProjectType::SALT_THE_EARTH, townId});
			choices.push_back({ProjectType::LAND_RECLAMATION, townId});
		}
		showChoices(townId, std::move(choices));
	};
	auto window = std::make_shared<CObjectListWindow>(categories, nullptr, "Governor Projects",
		"Choose a field of work.", select);
	ENGINE->windows().pushWindow(window);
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
	GAME->interface()->showYesNoDialog(quoteText(*town, choice, *quote) + "\n\nCommission this project?",
		[callback, townId, choice]
		{
			const auto * currentTown = callback->getTown(townId);
			if(currentTown && currentTown->getOwner() == GAME->interface()->playerID && GAME->interface()->makingTurn)
				callback->commissionGovernorProject(townId, choice.type, choice.target, choice.spell, choice.targetTiles, choice.focus);
		}, nullptr);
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
	std::vector<Choice> choices{{ProjectType::RESEARCH_PROGRAM, town.id}};
	for(const auto spell : newHorizonsGovernors::candidates(town))
		choices.push_back({newHorizonsGovernors::ProjectType::SPELL_RESEARCH, town.id, spell});
	showChoices(town.id, std::move(choices));
}
}
