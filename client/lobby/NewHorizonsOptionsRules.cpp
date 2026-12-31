/*
 * NewHorizonsOptionsRules.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsOptionsRules.h"
#include "NewHorizonsOptionsLayout.h"
#include "CSelectionBase.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/StartInfo.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/NewHorizonsNeutralArmies.h"
#include "../../lib/mapObjects/NewHorizonsRecruitmentGrowth.h"
#include "../../lib/mapping/CMapHeader.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/mapping/MapFormatSettings.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

namespace newHorizonsOptionsRules
{
namespace
{
std::string optionsRuleText(const std::string & textId)
{
	return LIBRARY->generaltexth->translate(textId);
}

std::vector<LeadershipMode> selectableModes()
{
	return {LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD};
}
}

NewHorizonsSliderRow::Definition leadership()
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
		return optionsRuleText(leadershipModes::nameTextId(start.extraOptionsInfo.requestedLeadershipMode()));
	};
	row.helpText = [](const StartInfo & start, int, bool editable)
	{
		auto text = optionsRuleText(leadershipModes::descriptionTextId(start.extraOptionsInfo.requestedLeadershipMode()));
		if(!editable)
			text += " " + optionsRuleText("vcmi.optionsTab.leadershipMode.fixed");
		return text;
	};
	return row;
}

NewHorizonsSliderRow::Definition neutralArmies()
{
	const auto installedPercent = []()
	{
		return newHorizonsNeutralArmies::percentage(*LIBRARY->engineSettings());
	};
	NewHorizonsSliderRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.neutralArmySize.title";
	row.positions = 100;
	row.helpHeight = newHorizonsOptionsLayout::NEUTRAL_ARMY_HELP;
	row.popupTextId = "vcmi.optionsTab.neutralArmySize.details";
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
			return optionsRuleText(start.mode == EStartMode::LOAD_GAME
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
	return row;
}

NewHorizonsSliderRow::Definition recruitmentGrowth()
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
			return optionsRuleText("vcmi.optionsTab.recruitmentGrowth.saved");
		if(start.extraOptionsInfo.recruitmentGrowthPercent)
			return std::to_string(percent(start)) + "%";
		auto label = MetaString::createFromTextID(mapRule()
			? "vcmi.optionsTab.recruitmentGrowth.map" : "vcmi.optionsTab.recruitmentGrowth.default");
		label.replaceNumber(percent(start));
		return label.toString(&GAME->translator());
	};
	row.helpText = [](const StartInfo &, int, bool)
	{
		return optionsRuleText("vcmi.optionsTab.recruitmentGrowth.help");
	};
	return row;
}

NewHorizonsToggleRow::Definition townDevelopment()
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
	return row;
}

NewHorizonsToggleRow::Definition march()
{
	NewHorizonsToggleRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.daysMarch.title";
	row.helpTextId = "vcmi.optionsTab.daysMarch.help";
	row.helpHeight = newHorizonsOptionsLayout::TOGGLE_HELP;
	row.enabled = [](const StartInfo & start) { return start.extraOptionsInfo.requestedDaysMarch(); };
	row.apply = [](ExtraOptionsInfo & info, bool on) { info.daysMarch = on; };
	return row;
}

NewHorizonsToggleRow::Definition caravans()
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
	return row;
}

NewHorizonsToggleRow::Definition fogOfWar()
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
	return row;
}
}
