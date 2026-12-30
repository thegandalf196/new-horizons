/*
 * RandomMapTabTemplates.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"

#include "RandomMapTab.h"
#include "MapRichnessWindow.h"

#include "../CServerHandler.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/ComboBox.h"
#include "../widgets/TextControls.h"
#include "../windows/GUIClasses.h"
#include "../windows/InfoWindows.h"

#include "../../lib/GameLibrary.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/rmg/CMapGenOptions.h"
#include "../../lib/rmg/CRmgTemplateStorage.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace
{
constexpr int TOURNAMENT_SIDES = 2;
}

std::vector<const CRmgTemplate *> RandomMapTab::offeredTemplates() const
{
	auto templates = LIBRARY->tplh->getTemplates();
	std::erase_if(templates, [this](const CRmgTemplate * candidate)
	{
		return candidate->hasSealedLands() != mapGenOptions->hasSealedLands()
			|| (tournament && !candidate->getPlayers().isInRange(TOURNAMENT_SIDES));
	});
	std::ranges::sort(templates, {}, &CRmgTemplate::getName);
	return templates;
}

std::string RandomMapTab::storageKey() const
{
	return tournament ? "tournament" : "rmg";
}

void RandomMapTab::applyTournamentPlayers()
{
	mapGenOptions->setHumanOrCpuPlayerCount(TOURNAMENT_SIDES);
	mapGenOptions->setCompOnlyPlayerCount(0);
}

void RandomMapTab::applyTournamentDefaults()
{
	mapGenOptions->setWidth(CMapHeader::MAP_SIZE_LARGE);
	mapGenOptions->setHeight(CMapHeader::MAP_SIZE_LARGE);
	mapGenOptions->setSealedLands(true);
	mapGenOptions->setRichness(usualRichness());
	applyTournamentPlayers();
	setMapGenOptions(mapGenOptions);
}

void RandomMapTab::setSealedLands(bool on)
{
	mapGenOptions->setSealedLands(on);
	applyTournamentPlayers();
	setMapGenOptions(mapGenOptions);
	updateMapInfoByHost();
}

rmg::MapRichness RandomMapTab::usualRichness() const
{
	const auto page = tournament ? rmg::MapRichness::forTournament() : rmg::MapRichness();
	const auto * source = mapGenOptions->getMapTemplate();
	return source ? source->getRichnessRules().usual(page) : page;
}

void RandomMapTab::openRichness()
{
	if(GAME->server().isGuest())
		return;
	const auto * source = mapGenOptions->getMapTemplate();
	const auto rules = source ? source->getRichnessRules() : rmg::RichnessRules();
	ENGINE->windows().createAndPushWindow<MapRichnessWindow>(mapGenOptions->getRichness(), usualRichness(), rules, [this](const rmg::MapRichness & richness)
	{
		mapGenOptions->setRichness(richness);
		updateMapInfoByHost();
	});
}

void RandomMapTab::showSealedLands()
{
	const bool sealed = mapGenOptions->hasSealedLands();
	if(auto toggle = widget<CToggleButton>("buttonSealedLands"))
		toggle->setSelectedSilent(sealed);
	if(auto about = widget<CMultiLineLabel>("aboutSealedLands"))
		about->setText(LIBRARY->generaltexth->translate(sealed ? "vcmi.tournament.sealedLands.about" : "vcmi.tournament.sealedLands.off"));
	if(auto water = widget<CToggleGroup>("groupWaterContent"); water && sealed)
		for(const auto & [id, toggle] : water->buttons)
			if(auto button = std::dynamic_pointer_cast<CToggleButton>(toggle))
				button->block(id != EWaterContent::NONE);
}

void RandomMapTab::initializeTemplateSelector()
{
	if(auto w = widget<ComboBox>("templateList"))
	{
		auto getTemplates = [this](){ return offeredTemplates(); };

		w->onConstructItems = [getTemplates](std::vector<const void *> & curItems){
			curItems.push_back(nullptr); //default template

			for(auto & t : getTemplates())
				curItems.push_back(t);
		};

		w->onSetItem = [&](const void * item){
			this->setTemplate(reinterpret_cast<const CRmgTemplate *>(item));
		};

		w->getItemText = [this](int idx, const void * item){
			if(item)
				return reinterpret_cast<const CRmgTemplate *>(item)->getName();
			if(idx == 0)
				return readText(variables["randomTemplate"]);
			return std::string("");
		};

		w->addCallback([this, getTemplates]() // no real dropdown... - instead open dialog
		{
			std::vector<std::string> texts;
			std::vector<std::string> popupTexts;
			texts.push_back(readText(variables["randomTemplate"]));
			popupTexts.push_back("");

			templateIndex = 0;
			auto selectedTemplate = mapGenOptions->getMapTemplate();
			const auto& templates = getTemplates();
			for(int i = 0; i < templates.size(); i++)
			{
				if(selectedTemplate)
				{
					if(templates[i]->getId() == selectedTemplate->getId())
						templateIndex = i + 1;
				}
				texts.push_back(templates[i]->getName());
				popupTexts.push_back("{" + templates[i]->getName() + "}" + (templates[i]->getDescription().empty() ? "" : "\n\n") + templates[i]->getDescription());
			}

			ENGINE->windows().popWindows(1);
			auto window = std::make_shared<CObjectListWindow>(texts, nullptr, LIBRARY->generaltexth->translate("vcmi.lobby.templatesSelect.hover"), LIBRARY->generaltexth->translate("vcmi.lobby.templatesSelect.help"), [this](int index){
				widget<ComboBox>("templateList")->setItem(index);
			}, templateIndex, std::vector<std::shared_ptr<IImage>>(), true, true);
			window->onPopup = [popupTexts](int index){
				if(!popupTexts[index].empty())
					CRClickPopup::createAndPush(popupTexts[index]);
			};
			ENGINE->windows().pushWindow(window);
		});
	}
}

void RandomMapTab::updateTemplateSelection()
{
	const auto * selectedTemplate = mapGenOptions->getMapTemplate();
	const auto text = selectedTemplate ? selectedTemplate->getName() : readText(variables["randomTemplate"]);
	for(const auto * name : {"templateButton", "templateList"})
	{
		if(auto button = widget<CButton>(name))
		{
			OBJECT_CONSTRUCTION_TARGETED(button.get());
			// Keep centered text clear of the stock field's arrow and bevels.
			auto label = std::make_shared<CLabel>(0, 0, EFonts::FONT_SMALL, ETextAlignment::CENTER,
				Colors::WHITE, text, std::max(1, button->pos.w - 32));
			button->setOverlay(label);
		}
	}
}

void RandomMapTab::setTemplate(const CRmgTemplate * tmpl)
{
	// A page left at its usual levels follows the new template.
	const bool untouched = mapGenOptions->getRichness() == usualRichness();
	mapGenOptions->setMapTemplate(tmpl);
	if(untouched)
		mapGenOptions->setRichness(usualRichness());
	else if(tmpl)
		mapGenOptions->setRichness(tmpl->getRichnessRules().limited(mapGenOptions->getRichness()));
	customMapSizeMode = false;
	setMapGenOptions(mapGenOptions);
	updateMapInfoByHost();
}
