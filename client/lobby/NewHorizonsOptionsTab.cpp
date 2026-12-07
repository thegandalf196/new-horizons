/*
 * NewHorizonsOptionsTab.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsOptionsTab.h"
#include "NewHorizonsOptionsRows.h"
#include "CSelectionBase.h"
#include "../CServerHandler.h"
#include "../GameInstance.h"
#include "../widgets/Images.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/mapObjects/NewHorizonsNeutralArmies.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

#include <chrono>
#include <cstdlib>
#include <thread>

namespace
{
std::string nhOptionsText(const std::string & textId)
{
	return LIBRARY->generaltexth->translate(textId);
}

bool nhHardModeSelectable()
{
	const char * flag = std::getenv("NH_DEV_LEADERSHIP_HARD");
	return flag && std::string(flag) == "1";
}
}

std::vector<LeadershipMode> NewHorizonsOptionsTab::selectableModes()
{
	std::vector<LeadershipMode> result = {LeadershipMode::NO, LeadershipMode::SOFT};
	if(nhHardModeSelectable())
		result.push_back(LeadershipMode::HARD);
	return result;
}

void NewHorizonsOptionsTab::applyCommandLineRequest()
{
	const auto & requested = settings["session"]["leadershipMode"];
	if(!requested.isString() || requested.String().empty())
		return;
	std::optional<LeadershipMode> mode;
	for(const auto candidate : {LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD})
		if(requested.String() == leadershipModes::key(candidate))
			mode = candidate;
	if(!mode)
		throw std::runtime_error("Unknown --leadership-mode " + requested.String() + "; use no, soft or hard");
	auto info = GAME->server().si->extraOptionsInfo;
	info.leadershipMode = mode;
	GAME->server().setExtraOptionsInfo(info);
	for(int attempt = 0; attempt < 200 && GAME->server().si->extraOptionsInfo.leadershipMode != mode; ++attempt)
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	if(GAME->server().si->extraOptionsInfo.leadershipMode != mode)
		throw std::runtime_error("Leadership mode request was not admitted by the host");
	logGlobal->info("Requested Leadership mode from the command line: %s", leadershipModes::key(*mode));
}

NewHorizonsOptionsTab::NewHorizonsOptionsTab()
	: OptionsTabBase(JsonPath::builtin("config/widgets/newHorizonsOptionsTab.json"))
{
	if(auto textureCampaignOverdraw = widget<CFilledTexture>("textureCampaignOverdraw"))
		textureCampaignOverdraw->disable();
	buildRows();
}

void NewHorizonsOptionsTab::buildRows()
{
	// One line per match rule, top to bottom. Add new rows at the end.
	addLeadershipRow();
	addNeutralArmyRow();
}

template<typename Row, typename Definition>
void NewHorizonsOptionsTab::addRow(Definition definition)
{
	OBJECT_CONSTRUCTION;
	auto row = std::make_shared<Row>(Point(NewHorizonsOptionsRow::LEFT, nextRowY), std::move(definition));
	nextRowY += row->height();
	rows.push_back(std::move(row));
}

void NewHorizonsOptionsTab::addLeadershipRow()
{
	NewHorizonsSliderRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.leadershipMode.title";
	row.positions = static_cast<int>(selectableModes().size());
	row.helpHeight = 40;
	row.position = [](const StartInfo & start)
	{
		const auto modes = selectableModes();
		const auto found = std::find(modes.begin(), modes.end(), start.extraOptionsInfo.requestedLeadershipMode());
		// A saved Hard match without the developer flag rests at the last stop; its text stays exact.
		return static_cast<int>(found == modes.end() ? modes.size() - 1 : found - modes.begin());
	};
	row.apply = [](ExtraOptionsInfo & info, int position)
	{
		const auto modes = selectableModes();
		if(position >= 0 && position < static_cast<int>(modes.size()))
			info.leadershipMode = modes.at(position);
	};
	row.valueText = [](const StartInfo & start, int)
	{
		return nhOptionsText(leadershipModes::nameTextId(start.extraOptionsInfo.requestedLeadershipMode()));
	};
	row.helpText = [](const StartInfo & start, int, bool editable)
	{
		auto text = nhOptionsText(leadershipModes::descriptionTextId(start.extraOptionsInfo.requestedLeadershipMode()));
		if(!editable)
			text += " " + nhOptionsText("vcmi.optionsTab.leadershipMode.fixed");
		return text;
	};
	addRow<NewHorizonsSliderRow>(std::move(row));
}

void NewHorizonsOptionsTab::addNeutralArmyRow()
{
	const auto installedPercent = []()
	{
		return newHorizonsNeutralArmies::percentage(*LIBRARY->engineSettings());
	};
	NewHorizonsSliderRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.neutralArmySize.title";
	row.positions = 100;
	row.helpHeight = 64;
	row.position = [installedPercent](const StartInfo & start)
	{
		return start.extraOptionsInfo.neutralArmySizePercent.value_or(installedPercent()) - 1;
	};
	row.apply = [](ExtraOptionsInfo & info, int position)
	{
		if(position < 0 || position >= 100)
			return;
		info.neutralArmySizePercent = position + 1;
		info.validateNeutralArmySize();
	};
	row.valueText = [](const StartInfo & start, int position)
	{
		if(!start.extraOptionsInfo.neutralArmySizePercent)
			return nhOptionsText(start.mode == EStartMode::LOAD_GAME
				? "vcmi.optionsTab.neutralArmySize.saved" : "vcmi.optionsTab.neutralArmySize.default");
		const int percent = position + 1;
		const auto fraction = percent % 100;
		return std::to_string(percent) + "% (" + std::to_string(percent / 100)
			+ "." + (fraction < 10 ? "0" : "") + std::to_string(fraction) + "x)";
	};
	row.helpText = [installedPercent](const StartInfo &, int, bool)
	{
		MetaString help;
		help.appendTextID("vcmi.optionsTab.neutralArmySize.help");
		help.replaceNumber(installedPercent());
		return help.toString(&GAME->translator());
	};
	addRow<NewHorizonsSliderRow>(std::move(row));
}

void NewHorizonsOptionsTab::recreate(bool campaign)
{
	OptionsTabBase::recreate(campaign);
	const auto * start = SEL ? SEL->getStartInfo() : nullptr;
	if(!start)
		return;
	const bool editable = NewHorizonsOptionsRow::canChangeStartOptions();
	for(const auto & row : rows)
		row->refresh(*start, editable);
}
