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
#include "NewHorizonsOptionsRows.h"
#include "TournamentOptions.h"
#include "CSelectionBase.h"
#include "../CServerHandler.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/NewHorizonsNeutralArmies.h"
#include "../../lib/mapObjects/NewHorizonsRecruitmentGrowth.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/mapping/MapFormatSettings.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

#include <algorithm>
#include <chrono>
#include <sstream>
#include <thread>

namespace
{
std::string nhOptionsText(const std::string & textId)
{
	return LIBRARY->generaltexth->translate(textId);
}

std::optional<newHorizonsLobbyDefaults::Values> storedLobbyDefaults()
{
	// A hand-edited settings file may hold anything here; read() validates the node itself.
	const JsonNode & section = settings["newHorizons"];
	if(!section.isStruct())
		return std::nullopt;
	return newHorizonsLobbyDefaults::read(section["lobbyDefaults"]);
}

void storeLobbyDefaults(const JsonNode & node)
{
	Settings stored = settings.write["newHorizons"]["lobbyDefaults"];
	stored->Struct() = node.Struct();
}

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
	request.validate();
	return request;
}
}

std::vector<LeadershipMode> NewHorizonsOptionsTab::selectableModes()
{
	return {LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD};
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
	, lobbyDefaults(openingTournament(GAME->server().newGameMode))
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
	addRecruitmentGrowthRow();
	addGovernorsRow();
	addMarchRow();
	addCaravansRow();
	addFogOfWarRow();
	// A new game chooses its tournament in the main menu; saved and running games only show it.
	if(!SEL || SEL->screenType != ESelectionScreen::newGame)
		addTournamentRow();
	// Not match rules: the footer keeps the player's own default for the rows above.
	addFooterLine();
	addDefaultsRow();
	addRestoreButton();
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
	row.helpHeight = newHorizonsOptionsLayout::LEADERSHIP_HELP;
	row.position = [](const StartInfo & start)
	{
		const auto modes = selectableModes();
		const auto found = std::find(modes.begin(), modes.end(), start.extraOptionsInfo.requestedLeadershipMode());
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
	row.helpHeight = newHorizonsOptionsLayout::NEUTRAL_ARMY_HELP;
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

void NewHorizonsOptionsTab::addRecruitmentGrowthRow()
{
	// A map format can author its own growth rule. An untouched control follows
	// it and says so; without one, the shown default is the rule that applies.
	const auto mapRule = []() -> std::optional<int>
	{
		const auto * selected = SEL ? SEL->getMapInfo() : nullptr;
		if(!selected || !selected->mapHeader || !LIBRARY->mapFormat->isSupported(selected->mapHeader->version))
			return std::nullopt;
		const auto & authored = LIBRARY->mapFormat->getMapping(selected->mapHeader->version)
			.getFormatSettings()["creatures"][newHorizonsRecruitmentGrowth::SETTING_KEY];
		if(authored.getType() != JsonNode::JsonType::DATA_INTEGER)
			return std::nullopt;
		return static_cast<int>(authored.Integer());
	};
	const auto percent = [mapRule](const StartInfo & start)
	{
		// A running game can have any captured map value, including one from an older save.
		if(SEL && SEL->screenType == ESelectionScreen::scenarioInfo && GAME->interface() && GAME->interface()->cb)
			return newHorizonsRecruitmentGrowth::percentage(GAME->interface()->cb->getSettings());
		if(start.extraOptionsInfo.recruitmentGrowthPercent)
			return static_cast<int>(*start.extraOptionsInfo.recruitmentGrowthPercent);
		return mapRule().value_or(newHorizonsRecruitmentGrowth::percentage(*LIBRARY->engineSettings()));
	};
	NewHorizonsSliderRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.recruitmentGrowth.title";
	row.positions = static_cast<int>(ExtraOptionsInfo::RECRUITMENT_GROWTH_CHOICES.size());
	row.helpHeight = newHorizonsOptionsLayout::RECRUITMENT_GROWTH_HELP;
	row.position = [percent](const StartInfo & start)
	{
		const auto & choices = ExtraOptionsInfo::RECRUITMENT_GROWTH_CHOICES;
		const auto selected = percent(start);
		const auto found = std::find(choices.begin(), choices.end(), selected);
		return found == choices.end() ? 0 : static_cast<int>(found - choices.begin());
	};
	row.apply = [](ExtraOptionsInfo & info, int position)
	{
		const auto & choices = ExtraOptionsInfo::RECRUITMENT_GROWTH_CHOICES;
		if(position < 0 || position >= static_cast<int>(choices.size()))
			return;
		info.recruitmentGrowthPercent = choices.at(position);
		info.validateRecruitmentGrowth();
	};
	row.valueText = [percent, mapRule](const StartInfo & start, int)
	{
		if(SEL && SEL->screenType == ESelectionScreen::scenarioInfo)
			return std::to_string(percent(start)) + "%";
		if(start.mode == EStartMode::LOAD_GAME)
			return nhOptionsText("vcmi.optionsTab.recruitmentGrowth.saved");
		if(start.extraOptionsInfo.recruitmentGrowthPercent)
			return std::to_string(percent(start)) + "%";
		auto label = MetaString::createFromTextID(mapRule()
			? "vcmi.optionsTab.recruitmentGrowth.map" : "vcmi.optionsTab.recruitmentGrowth.default");
		label.replaceNumber(percent(start));
		return label.toString(&GAME->translator());
	};
	row.helpText = [](const StartInfo &, int, bool)
	{
		return nhOptionsText("vcmi.optionsTab.recruitmentGrowth.help");
	};
	addRow<NewHorizonsSliderRow>(std::move(row));
}

void NewHorizonsOptionsTab::addGovernorsRow()
{
	NewHorizonsToggleRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.governors.title";
	row.helpTextId = "vcmi.optionsTab.governors.help";
	row.helpHeight = newHorizonsOptionsLayout::TOGGLE_HELP;
	row.enabled = [](const StartInfo & start)
	{
		// In a running game the captured rule is exact: saves older than the
		// request (and maps that disabled Governors) carry no request.
		if(SEL && SEL->screenType == ESelectionScreen::scenarioInfo && GAME->interface() && GAME->interface()->cb)
			return GAME->interface()->cb->areGovernorsEnabled();
		return !start.extraOptionsInfo.tournament && start.extraOptionsInfo.governors.value_or(true);
	};
	row.locked = [](const StartInfo & start) { return start.extraOptionsInfo.tournament.has_value(); };
	row.apply = [](ExtraOptionsInfo & info, bool enabled)
	{
		info.governors = enabled;
	};
	addRow<NewHorizonsToggleRow>(std::move(row));
}

void NewHorizonsOptionsTab::addMarchRow()
{
	NewHorizonsToggleRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.daysMarch.title";
	row.helpTextId = "vcmi.optionsTab.daysMarch.help";
	row.helpHeight = newHorizonsOptionsLayout::TOGGLE_HELP;
	row.enabled = [](const StartInfo & start) { return start.extraOptionsInfo.requestedDaysMarch(); };
	row.apply = [](ExtraOptionsInfo & info, bool on) { info.daysMarch = on; };
	addRow<NewHorizonsToggleRow>(std::move(row));
}

void NewHorizonsOptionsTab::addCaravansRow()
{
	NewHorizonsToggleRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.caravans.title";
	row.helpTextId = "vcmi.optionsTab.caravans.help";
	row.helpHeight = newHorizonsOptionsLayout::TOGGLE_HELP;
	row.enabled = [](const StartInfo & start)
	{
		// A running game shows the captured rule: installed rules may also disable caravans.
		if(SEL && SEL->screenType == ESelectionScreen::scenarioInfo && GAME->interface() && GAME->interface()->cb)
			return GAME->interface()->cb->areCaravansEnabled();
		return start.extraOptionsInfo.requestedCaravans();
	};
	row.apply = [](ExtraOptionsInfo & info, bool on) { info.caravans = on; };
	addRow<NewHorizonsToggleRow>(std::move(row));
}

void NewHorizonsOptionsTab::addFogOfWarRow()
{
	NewHorizonsToggleRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.fogOfWar.title";
	row.helpTextId = "vcmi.optionsTab.fogOfWar.help";
	row.helpHeight = newHorizonsOptionsLayout::ONE_LINE_HELP;
	row.enabled = [](const StartInfo & start)
	{
		// A running game shows the captured rule: saves older than the request carry none.
		if(SEL && SEL->screenType == ESelectionScreen::scenarioInfo && GAME->interface() && GAME->interface()->cb)
			return GAME->interface()->cb->isFogOfWarEnabled();
		return start.extraOptionsInfo.requestedFogOfWar();
	};
	row.apply = [](ExtraOptionsInfo & info, bool on) { info.fogOfWar = on; };
	addRow<NewHorizonsToggleRow>(std::move(row));
}

void NewHorizonsOptionsTab::addTournamentRow()
{
	OBJECT_CONSTRUCTION;
	auto row = std::make_shared<TournamentOptionsRow>(Point(NewHorizonsOptionsRow::LEFT, nextRowY));
	nextRowY += row->height();
	rows.push_back(std::move(row));
}

void NewHorizonsOptionsTab::addFooterLine()
{
	OBJECT_CONSTRUCTION;
	// A piece of the panel's own lower frame line.
	constexpr Point LINE_IN_BACKGROUND(63, 567);
	constexpr int LINE_WIDTH = 318;
	footerLine = std::make_shared<CPicture>(ImagePath::builtin("AdventureOptionsBackgroundClear"),
		Rect(LINE_IN_BACKGROUND, Point(LINE_WIDTH, 3)), LINE_IN_BACKGROUND.x, newHorizonsOptionsLayout::FOOTER_LINE_Y);
	footerLine->disable();
}

void NewHorizonsOptionsTab::addDefaultsRow()
{
	NewHorizonsToggleRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.newHorizonsDefaults.title";
	row.helpTextId = "vcmi.optionsTab.newHorizonsDefaults.help";
	row.helpHeight = newHorizonsOptionsLayout::FOOTER_HELP;
	row.boxY = newHorizonsOptionsLayout::FOOTER_BOX_Y;
	row.enabled = [](const StartInfo &) { return storedLobbyDefaults().has_value(); };
	row.toggled = [](bool on)
	{
		const auto * start = SEL ? SEL->getStartInfo() : nullptr;
		if(!start || !NewHorizonsOptionsRow::canChangeStartOptions())
			return;
		storeLobbyDefaults(on ? newHorizonsLobbyDefaults::write(newHorizonsLobbyDefaults::capture(start->extraOptionsInfo))
			: newHorizonsLobbyDefaults::cleared());
	};
	OBJECT_CONSTRUCTION;
	defaultsRow = std::make_shared<NewHorizonsToggleRow>(
		Point(NewHorizonsOptionsRow::LEFT, newHorizonsOptionsLayout::FOOTER_ROW_Y), std::move(row));
	// Saved games, guests and the in-game scenario information never show it.
	defaultsRow->disable();
}

void NewHorizonsOptionsTab::addRestoreButton()
{
	OBJECT_CONSTRUCTION;
	constexpr int BUTTON_WIDTH = 102; // config/widgets/buttons/nhOptionsRestore.json
	const Point origin(NewHorizonsOptionsRow::LEFT + NewHorizonsOptionsRow::WIDTH - BUTTON_WIDTH,
		newHorizonsOptionsLayout::FOOTER_ROW_Y + newHorizonsOptionsLayout::FOOTER_BOX_Y);
	restoreButton = std::make_shared<CButton>(origin, AnimationPath::builtin("nhOptionsRestore"),
		CButton::tooltipLocalized("vcmi.optionsTab.newHorizonsRestore"),
		[]() { NewHorizonsOptionsRow::submit(newHorizonsLobbyDefaults::restoreBuiltIn); });
	restoreButton->setTextOverlay(nhOptionsText("vcmi.optionsTab.newHorizonsRestore.hover"), FONT_SMALL, Colors::YELLOW);
	// Like "Use as default": hidden where the options cannot be changed.
	restoreButton->disable();
}

void NewHorizonsOptionsTab::synchronizeLobbyDefaults(const StartInfo & start)
{
	const auto step = lobbyDefaults.update(start.extraOptionsInfo, storedLobbyDefaults());
	if(step.store)
		storeLobbyDefaults(newHorizonsLobbyDefaults::write(*step.store));
	if(step.request)
		GAME->server().setExtraOptionsInfo(*step.request);
}

void NewHorizonsOptionsTab::recreate(bool campaign)
{
	OptionsTabBase::recreate(campaign);
	const auto * start = SEL ? SEL->getStartInfo() : nullptr;
	if(!start)
		return;
	const bool editable = NewHorizonsOptionsRow::canChangeStartOptions();
	// Only the host of a fresh new game: loads, campaigns and guests keep their options.
	// A battle also starts with the player's own default, though it offers no change.
	if(NewHorizonsOptionsRow::hostsNewGame())
		synchronizeLobbyDefaults(*start);
	for(const auto & row : rows)
		row->refresh(*start, editable);
	defaultsRow->refresh(*start, editable);
	footerLine->setEnabled(editable);
	defaultsRow->setEnabled(editable);
	restoreButton->setEnabled(editable);
	// Nothing to restore: the button stays visible but cannot be pressed.
	restoreButton->block(newHorizonsLobbyDefaults::isBuiltIn(start->extraOptionsInfo));
}
