/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorResearchUI.h"
#include "GovernorProjectUI.h"
#include "CCastleInterface.h"
#include "GUIClasses.h"
#include "InfoWindows.h"
#include "NewHorizonsGuildSpellHelp.h"
#include "../ClientNetPackVisitors.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/CComponent.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/ObjectLists.h"
#include "../widgets/TextControls.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/networkPacks/GovernorResearchPacks.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/SpellSchoolHandler.h"

namespace
{
std::string levelAndSchool(SpellID spell)
{
	const auto callback = GAME->interface()->cb;
	std::string result = "Level " + std::to_string(callback->getSpellLevel(spell));
	for(const auto school : newHorizonsMagic::spellSchools(callback->getMagicRules(), spell))
		result += " — " + LIBRARY->spellSchoolHandler->getById(school)->getNameTranslated();
	return result;
}

std::string spellHelp(ObjectInstanceID townId, SpellID spellId)
{
	const auto * spell = spellId.toSpell();
	const auto callback = GAME->interface()->cb;
	const auto * town = callback->getTown(townId);
	std::string result = spell->getDescriptionTranslated(0);
	const auto requirement = newHorizonsGuildSpellHelp::acquisitionRequirement(callback->getMagicRules(), spell,
		town ? town->getVisitingHero() : nullptr);
	if(!requirement.empty())
		result += "\n\n" + requirement.toString(&GAME->translator());
	result += "\n\nResearch adds this spell without replacing another. At completion, eligible visiting and garrisoned heroes learn it; later visitors may also learn it. A spellbook and normal learning requirements apply.";
	return result;
}

std::string commissionBlocker(const CGTownInstance & town)
{
	if(town.getOwner() != GAME->interface()->playerID)
		return "Only the town's owner can commission research.";
	if(!GAME->interface()->makingTurn)
		return "Commission research during your turn.";
	const auto * governor = newHorizonsEstates::townSteward(town);
	if(!governor)
		return "Appoint a governor through Town Administration.";
	return {};
}

class ResearchSpellRow final : public CIntObject
{
	ObjectInstanceID townId;
	SpellID spellId;
	std::shared_ptr<CSpellScrollPresentation> icon;
	std::shared_ptr<CLabel> name;
	std::shared_ptr<CLabel> school;

public:
	ResearchSpellRow(ObjectInstanceID town, SpellID spell)
		: CIntObject(SHOW_POPUP | LCLICK), townId(town), spellId(spell)
	{
		OBJECT_CONSTRUCTION;
		pos.w = 562;
		pos.h = 66;
		icon = std::make_shared<CSpellScrollPresentation>(spell, Point(0, 0), true);
		icon->setInputEnabled(false);
		name = std::make_shared<CLabel>(94, 11, FONT_MEDIUM, ETextAlignment::TOPLEFT,
			Colors::YELLOW, spell.toSpell()->getNameTranslated(), 455);
		school = std::make_shared<CLabel>(94, 35, FONT_SMALL, ETextAlignment::TOPLEFT,
			Colors::WHITE, levelAndSchool(spell), 455);
	}

	void showPopupWindow(const Point &) override
	{
		CRClickPopup::createAndPush(spellHelp(townId, spellId), std::make_shared<CComponent>(ComponentType::SPELL, spellId));
	}

	void clickPressed(const Point &) override
	{
		GAME->interface()->showInfoDialog(spellHelp(townId, spellId),
			std::make_shared<CComponent>(ComponentType::SPELL, spellId));
	}
};
}

CGovernorResearchWindow::CGovernorResearchWindow(ObjectInstanceID town)
	: CWindowObject(BORDERED, ImagePath::builtin("newHorizonsAdventureGuildBackground.png")), townId(town)
{
	updateResearch(town);
}

std::shared_ptr<CIntObject> CGovernorResearchWindow::createSpellRow(size_t index)
{
	if(index >= completedSpells.size())
		return {};
	return std::make_shared<ResearchSpellRow>(townId, completedSpells[index]);
}

void CGovernorResearchWindow::showProject(const CGTownInstance & town)
{
	const auto & project = town.governorResearch;
	std::string title = "No research commission in progress.";
	std::string detail = commissionBlocker(town);
	if(newHorizonsGovernors::projectsEnabled(*town.cb))
	{
		const auto active = GAME->interface()->cb->getGovernorProject(town.id);
		if(!active.empty())
		{
			title = governorProjectUI::projectName(active);
			detail = governorProjectUI::progressText(town, active);
		}
		else if(detail.empty())
			detail = "Choose a spell for the Mage Guild to research.";
	}
	else if(project.activeSpell != SpellID::NONE)
	{
		const auto terms = newHorizonsGovernors::quote(GAME->interface()->cb->getSpellLevel(project.activeSpell));
		title = project.activeSpell.toSpell()->getNameTranslated() + " — "
			+ std::to_string(project.daysCompleted) + "/" + std::to_string(terms.days) + " days";
		const auto * governor = newHorizonsEstates::townSteward(town);
		detail = !governor ? "Paused — appoint a governor to resume this commission."
			: !newHorizonsGovernors::isServing(town) ? "Paused — governor must return to this town."
			: "Advances at dawn while the governor visits or garrisons this town.";
	}
	else if(detail.empty())
		detail = newHorizonsGovernors::candidates(town).empty()
			? "No eligible spells remain for this Mage Guild."
			: "Choose a spell for the Mage Guild to research.";
	elements.push_back(std::make_shared<CLabel>(30, 73, FONT_MEDIUM, ETextAlignment::TOPLEFT,
		Colors::YELLOW, title, 580));
	elements.push_back(std::make_shared<CLabel>(30, 99, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::WHITE, detail, 580));
}

CGovernorResearchWindow::Presentation CGovernorResearchWindow::presentation(const CGTownInstance & town) const
{
	const auto * governor = newHorizonsEstates::townSteward(town);
	const auto project = GAME->interface()->cb->getGovernorProject(town.id);
	return {town.governorResearch, project,
		newHorizonsGovernors::workPerDawn(town, project.type, project.spell),
		GAME->interface()->cb->getResourceAmount(), town.getOwner(),
		governor ? governor->id : ObjectInstanceID::NONE,
		newHorizonsGovernors::projectsEnabled(*town.cb) ? newHorizonsGovernors::canWorkOnProject(town) : newHorizonsGovernors::isServing(town),
		GAME->interface()->makingTurn, town.mageGuildLevel(), newHorizonsGovernors::radius(town)};
}

void CGovernorResearchWindow::refreshIfChanged()
{
	const auto * town = GAME->interface()->cb->getTown(townId);
	if(town && (!lastPresentation || *lastPresentation != presentation(*town)))
		updateResearch(townId);
}

void CGovernorResearchWindow::show(Canvas & to)
{
	refreshIfChanged();
	CWindowObject::show(to);
}

void CGovernorResearchWindow::showAll(Canvas & to)
{
	refreshIfChanged();
	CWindowObject::showAll(to);
}

void CGovernorResearchWindow::updateResearch(ObjectInstanceID town)
{
	if(town != townId)
		return;
	const auto callback = GAME->interface()->cb;
	const auto * currentTown = callback->getTown(townId);
	if(!currentTown)
		return;
	// Cache first because label and button setters can synchronously redraw.
	lastPresentation = presentation(*currentTown);
	OBJECT_CONSTRUCTION;
	elements.clear();
	completedList.reset();
	commissionButton.reset();
	closeButton.reset();
	completedSpells.assign(currentTown->governorResearch.completed.begin(), currentTown->governorResearch.completed.end());
	std::ranges::sort(completedSpells, [callback](SpellID left, SpellID right)
	{
		const int leftLevel = callback->getSpellLevel(left);
		const int rightLevel = callback->getSpellLevel(right);
		return leftLevel != rightLevel ? leftLevel < rightLevel : left < right;
	});
	elements.push_back(std::make_shared<CLabel>(320, 20, FONT_BIG, ETextAlignment::CENTER,
		Colors::YELLOW, "Spell Research", 590));
	elements.push_back(std::make_shared<CLabel>(320, 49, FONT_SMALL, ETextAlignment::CENTER,
		Colors::WHITE, "Completed research adds spells to this town's learning list.", 560));
	showProject(*currentTown);
	elements.push_back(std::make_shared<TransparentFilledRectangle>(Rect(18, 138, 604, 235),
		ColorRGBA(35, 21, 13, 92), ColorRGBA(154, 119, 66, 255)));
	elements.push_back(std::make_shared<CLabel>(30, 147, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::YELLOW, "Researched spells", 540));
	if(completedSpells.empty())
		elements.push_back(std::make_shared<CLabel>(320, 247, FONT_MEDIUM, ETextAlignment::CENTER,
			Colors::WHITE, "This town has completed no spell research yet.", 550));
	else
		completedList = std::make_shared<CListBox>([this](size_t index) { return createSpellRow(index); },
			Point(30, 168), Point(0, 66), 3, completedSpells.size(), 0,
			completedSpells.size() > 3 ? 1 : 0, Rect(596, 168, 198, 198));
	commissionButton = std::make_shared<CButton>(Point(26, 391), AnimationPath::builtin("settingsWindow/button190"),
		CButton::tooltip("Commission Research", "Choose a combat spell, inspect its cost, and commission the Mage Guild."),
		[this] { chooseCommission(); });
	commissionButton->setTextOverlay("Commission Research", FONT_SMALL, Colors::YELLOW);
	commissionButton->block((newHorizonsGovernors::projectsEnabled(*callback)
		? !callback->getGovernorProject(townId).empty() : currentTown->governorResearch.activeSpell != SpellID::NONE)
		|| !commissionBlocker(*currentTown).empty() || newHorizonsGovernors::candidates(*currentTown).empty());
	const auto funds = callback->getResourceAmount();
	elements.push_back(std::make_shared<CLabel>(237, 400, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::WHITE, std::to_string(funds[EGameResID::GOLD]) + " Gold, "
			+ std::to_string(funds[EGameResID::GEMS]) + " Gems", 300));
	closeButton = std::make_shared<CButton>(Point(pos.w - 72, pos.h - 38), AnimationPath::builtin("IOKAY.DEF"),
		CButton::tooltip("Return", "Return to the Mage Guild."), [this] { close(); }, EShortcut::GLOBAL_RETURN);
	updateShadow();
	redraw();
}

void CGovernorResearchWindow::chooseCommission()
{
	const auto callback = GAME->interface()->cb;
	const auto * town = callback->getTown(townId);
	if(town && newHorizonsGovernors::projectsEnabled(*callback))
	{
		governorProjectUI::showResearchCommissions(*town);
		return;
	}
	if(!town || town->governorResearch.activeSpell != SpellID::NONE || !commissionBlocker(*town).empty())
		return;
	const auto choices = newHorizonsGovernors::candidates(*town);
	std::vector<std::string> labels;
	for(const auto spell : choices)
	{
		const auto terms = newHorizonsGovernors::quote(callback->getSpellLevel(spell));
		labels.push_back(spell.toSpell()->getNameTranslated() + " — " + std::to_string(terms.days)
			+ " days — " + governorProjectUI::costText(terms.cost));
	}
	if(labels.empty())
		return;
	const auto selectedTown = townId;
	auto choose = [callback, selectedTown, choices](int index)
	{
		if(index < 0 || static_cast<size_t>(index) >= choices.size())
			return;
		const auto spell = choices[index];
		const auto terms = newHorizonsGovernors::quote(callback->getSpellLevel(spell));
		if(!callback->getResourceAmount().canAfford(terms.cost))
		{
			GAME->interface()->showInfoDialog("The kingdom cannot afford this commission.");
			return;
		}
		const auto confirm = "Research " + spell.toSpell()->getNameTranslated() + " for " + governorProjectUI::costText(terms.cost)
			+ "?\n\nThe Mage Guild requires " + std::to_string(terms.days)
			+ " days with the governor visiting or garrisoned in this town at dawn. Payment is due now.";
		GAME->interface()->showYesNoDialog(confirm, [callback, selectedTown, spell]
		{
			callback->commissionGovernorResearch(selectedTown, spell);
		}, nullptr, {std::make_shared<CComponent>(ComponentType::SPELL, spell)});
	};
	auto window = std::make_shared<CObjectListWindow>(labels, nullptr, "Commission Research",
		"Choose a spell, then confirm its commission.", choose);
	window->onPopup = [selectedTown, choices](int index)
	{
		if(index >= 0 && static_cast<size_t>(index) < choices.size())
			CRClickPopup::createAndPush(spellHelp(selectedTown, choices[index]),
				std::make_shared<CComponent>(ComponentType::SPELL, choices[index]));
	};
	ENGINE->windows().pushWindow(window);
}

void ApplyClientNetPackVisitor::visitGovernorResearchChanged(GovernorResearchChanged & pack)
{
	SetResources notification;
	notification.player = pack.owner;
	visitSetResources(notification);
	if(settings["session"]["headless"].Bool())
		return;
	for(const auto & window : ENGINE->windows().findWindows<CGovernorResearchWindow>())
		window->updateResearch(pack.town);
	for(const auto & window : ENGINE->windows().findWindows<CCastleInterface>())
		if(window->town->id == pack.town)
			window->refreshIncome();
}
