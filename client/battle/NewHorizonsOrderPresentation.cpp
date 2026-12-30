/*
 * NewHorizonsOrderPresentation.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "NewHorizonsOrderPresentation.h"
#include "../GameInstance.h"
#include "../../lib/texts/MetaString.h"

namespace newHorizonsOrderPresentation
{
namespace
{
const std::string orderPriceColour = "#D69668";

std::string commandText(HeroCommand command, const std::string & part)
{
	return text(heroCommands::key(command) + "." + part);
}

std::string price(const std::string & what)
{
	return "{" + orderPriceColour + "|" + what + "}";
}
}

AnimationPath icon(HeroCommand command)
{
	switch(command)
	{
	// These two took over the picture of the Order that they replace.
	case HeroCommand::PRESS_THE_ATTACK: return AnimationPath::builtin("NH_charge_button");
	case HeroCommand::STAND_READY: return AnimationPath::builtin("NH_brace_button");
	default: return AnimationPath::builtin("NH_" + heroCommands::key(command) + "_button");
	}
}

std::string text(const std::string & name)
{
	return MetaString::createFromTextID("new-horizons.combat.orders." + name).toString(&GAME->translator());
}

std::string text(HeroCommand command, const std::string & part, const heroCommands::CommandValues & values)
{
	auto result = MetaString::createFromTextID("new-horizons.combat.orders." + heroCommands::key(command) + "." + part);
	result.replaceNumber(values.percent);
	result.replaceNumber(values.pricePercent);
	return result.toString(&GAME->translator());
}

std::string name(HeroCommand command)
{
	return heroCommands::isStance(command) || heroCommands::needsTarget(command)
		? commandText(command, "name") : text("unknown");
}

std::string tile(HeroCommand command, const heroCommands::CommandValues & values)
{
	auto result = text(command, "gain", values);
	if(heroCommands::isStance(command))
		result += "\n" + price(text(command, "price", {values.pricePercent, 0, 0}));
	return result;
}

std::string hover(HeroCommand command, const std::optional<heroCommands::CommandValues> & values)
{
	return values ? text(command, "hover", *values) : name(command);
}

std::string help(HeroCommand command, const std::optional<heroCommands::CommandValues> & values, const std::string & note)
{
	std::string result = "{" + name(command) + "}\n\n" + commandText(command, "description");
	if(values)
	{
		result += "\n\n" + text(command, "now", *values);
		if(heroCommands::isStance(command))
			result += "\n" + price(text(command, "nowPrice", {values->pricePercent, 0, 0}));
	}
	if(!note.empty())
		result += "\n\n" + note;
	return result + "\n\n{" + text(heroCommands::isStance(command) ? "stanceDuration" : "orderDuration") + "}";
}
}
