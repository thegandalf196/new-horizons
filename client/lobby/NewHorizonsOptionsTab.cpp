/*
 * NewHorizonsOptionsTab.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsOptionsTab.h"
#include "NewHorizonsOptionsLayout.h"
#include "NewHorizonsOptionsRules.h"
#include "TournamentOptions.h"
#include "CSelectionBase.h"
#include "../CServerHandler.h"
#include "../GameInstance.h"
#include "../widgets/Images.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/StartInfo.h"

#include <chrono>
#include <sstream>
#include <thread>

namespace
{
/// Send one headless start request to the host and wait until the lobby admits it.
void submitCommandLineRequest(const std::string & name, const std::function<void(ExtraOptionsInfo &)> & change,
	const std::function<bool(const ExtraOptionsInfo &)> & admitted)
{
	auto info = GAME->server().si->extraOptionsInfo;
	change(info);
	GAME->server().setExtraOptionsInfo(info);
	for(int attempt = 0; attempt < 200 && !admitted(GAME->server().si->extraOptionsInfo); ++attempt)
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	if(!admitted(GAME->server().si->extraOptionsInfo))
		throw std::runtime_error(name + " request was not admitted by the host");
}
}

namespace
{
std::optional<tournament::Request> tournamentFromCommandLine()
{
	const auto & format = settings["session"]["tournament"];
	if(!format.isString() || format.String().empty())
		return std::nullopt;
	auto request = tournament::Request::withDefaults(std::stoi(format.String()));
	const auto & days = settings["session"]["tournamentDays"];
	if(days.isString() && !days.String().empty())
	{
		request.days.clear();
		std::istringstream list(days.String());
		for(std::string day; std::getline(list, day, ',');)
			request.days.push_back(std::stoi(day));
		if(request.fights() != std::stoi(format.String()))
			throw std::runtime_error("--tournament-days must name one day for each fight of --tournament");
	}
	const auto & heroReturns = settings["session"]["tournamentReturn"];
	if(heroReturns.isString() && !heroReturns.String().empty())
	{
		if(heroReturns.String() != "on" && heroReturns.String() != "off")
			throw std::runtime_error("Unknown --tournament-return " + heroReturns.String() + "; use on or off");
		request.heroReturns = heroReturns.String() == "on";
	}
	request.validate();
	return request;
}
}

void NewHorizonsOptionsTab::applyCommandLineRequest()
{
	const auto & leadership = settings["session"]["leadershipMode"];
	if(leadership.isString() && !leadership.String().empty())
	{
		std::optional<LeadershipMode> mode;
		for(const auto candidate : {LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD})
			if(leadership.String() == leadershipModes::key(candidate))
				mode = candidate;
		if(!mode)
			throw std::runtime_error("Unknown --leadership-mode " + leadership.String() + "; use no, soft or hard");
		submitCommandLineRequest("Leadership mode", [mode](ExtraOptionsInfo & info) { info.leadershipMode = mode; },
			[mode](const ExtraOptionsInfo & info) { return info.leadershipMode == mode; });
		logGlobal->info("Requested Leadership mode from the command line: %s", leadershipModes::key(*mode));
	}
	const auto & governors = settings["session"]["governors"];
	if(governors.isString() && !governors.String().empty())
	{
		if(governors.String() != "on" && governors.String() != "off")
			throw std::runtime_error("Unknown --governors " + governors.String() + "; use on or off");
		const std::optional<bool> enabled = governors.String() == "on";
		submitCommandLineRequest("Town Development", [enabled](ExtraOptionsInfo & info) { info.governors = enabled; },
			[enabled](const ExtraOptionsInfo & info) { return info.governors == enabled; });
		logGlobal->info("Requested Governors from the command line: %s", governors.String());
	}
	const auto & daysMarch = settings["session"]["daysMarch"];
	if(daysMarch.isString() && !daysMarch.String().empty())
	{
		if(daysMarch.String() != "on" && daysMarch.String() != "off")
			throw std::runtime_error("Unknown --days-march " + daysMarch.String() + "; use on or off");
		const std::optional<bool> enabled = daysMarch.String() == "on";
		submitCommandLineRequest("Day's March", [enabled](ExtraOptionsInfo & info) { info.daysMarch = enabled; },
			[enabled](const ExtraOptionsInfo & info) { return info.daysMarch == enabled; });
		logGlobal->info("Requested Day's March from the command line: %s", daysMarch.String());
	}
	const auto & caravans = settings["session"]["caravans"];
	if(caravans.isString() && !caravans.String().empty())
	{
		if(caravans.String() != "on" && caravans.String() != "off")
			throw std::runtime_error("Unknown --caravans " + caravans.String() + "; use on or off");
		const std::optional<bool> enabled = caravans.String() == "on";
		submitCommandLineRequest("Caravans", [enabled](ExtraOptionsInfo & info) { info.caravans = enabled; },
			[enabled](const ExtraOptionsInfo & info) { return info.caravans == enabled; });
		logGlobal->info("Requested Caravans from the command line: %s", caravans.String());
	}
	const auto & fogOfWar = settings["session"]["fogOfWar"];
	if(fogOfWar.isString() && !fogOfWar.String().empty())
	{
		if(fogOfWar.String() != "on" && fogOfWar.String() != "off")
			throw std::runtime_error("Unknown --fog-of-war " + fogOfWar.String() + "; use on or off");
		const std::optional<bool> enabled = fogOfWar.String() == "on";
		submitCommandLineRequest("Fog of War", [enabled](ExtraOptionsInfo & info) { info.fogOfWar = enabled; },
			[enabled](const ExtraOptionsInfo & info) { return info.fogOfWar == enabled; });
		logGlobal->info("Requested Fog of War from the command line: %s", fogOfWar.String());
	}
	if(const auto request = tournamentFromCommandLine())
	{
		submitCommandLineRequest("Tournament", [&request](ExtraOptionsInfo & info) { info.tournament = request; },
			[&request](const ExtraOptionsInfo & info) { return info.tournament == request; });
		logGlobal->info("Requested a tournament from the command line: best of %d", request->fights());
	}
}

NewHorizonsOptionsTab::NewHorizonsOptionsTab()
	: OptionsTabBase(JsonPath::builtin("config/widgets/newHorizonsOptionsTab.json"))
	, nextRowY(newHorizonsOptionsLayout::FIRST_ROW_Y)
{
	using namespace newHorizonsOptionsRules;
	if(auto textureCampaignOverdraw = widget<CFilledTexture>("textureCampaignOverdraw"))
		textureCampaignOverdraw->disable();
	addRow<NewHorizonsSliderRow>(leadership());
	addRow<NewHorizonsSliderRow>(neutralArmies());
	addRow<NewHorizonsSliderRow>(recruitmentGrowth());
	addRow<NewHorizonsToggleRow>(townDevelopment());
	addRow<NewHorizonsToggleRow>(march());
	addRow<NewHorizonsToggleRow>(newHorizonsOptionsRules::caravans());
	addRow<NewHorizonsToggleRow>(fogOfWar());
	addRow<TournamentOptionsRow>();
}

template<typename Row, typename... Definition>
void NewHorizonsOptionsTab::addRow(Definition... definition)
{
	OBJECT_CONSTRUCTION;
	auto row = std::make_shared<Row>(Point(NewHorizonsOptionsRow::LEFT, nextRowY), std::move(definition)...);
	nextRowY += row->height();
	rows.push_back(std::move(row));
}

void NewHorizonsOptionsTab::recreate(bool campaign)
{
	OptionsTabBase::recreate(campaign);
	if(const auto * start = SEL ? SEL->getStartInfo() : nullptr)
		for(const auto & row : rows)
			row->refresh(*start, false);
}
