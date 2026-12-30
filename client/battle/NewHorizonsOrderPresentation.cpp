/*
 * NewHorizonsOrderPresentation.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "NewHorizonsOrderPresentation.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"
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

/// Half of an odd percentage has a tenth to show.
std::string percentWithTenths(int basisPoints)
{
	const int tenths = basisPoints / 10;
	return std::to_string(tenths / 10) + (tenths % 10 ? "." + std::to_string(tenths % 10) : "");
}

/// Iron Discipline's part of Hold the Line; empty without it.
std::string ironDisciplineLine(const heroCommands::CommandValues & values)
{
	if(values.magicResistanceBasisPoints == 0)
		return {};
	auto result = MetaString::createFromTextID("new-horizons.combat.orders.holdTheLine.ironDiscipline");
	result.replaceRawString(percentWithTenths(values.magicResistanceBasisPoints));
	return result.toString(LIBRARY->generaltexth.get());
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
	return MetaString::createFromTextID("new-horizons.combat.orders." + name).toString(LIBRARY->generaltexth.get());
}

std::string text(HeroCommand command, const std::string & part, const heroCommands::CommandValues & values)
{
	auto result = MetaString::createFromTextID("new-horizons.combat.orders." + heroCommands::key(command) + "." + part);
	result.replaceNumber(values.percent);
	result.replaceNumber(values.pricePercent);
	return result.toString(LIBRARY->generaltexth.get());
}

std::string name(HeroCommand command)
{
	return heroCommands::isStance(command) || heroCommands::needsTarget(command)
		? commandText(command, "name") : text("unknown");
}

std::string shortName(HeroCommand command)
{
	return command == HeroCommand::PRESS_THE_ATTACK ? commandText(command, "short") : name(command);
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

std::string help(HeroCommand command, const std::optional<heroCommands::CommandValues> & values,
	const std::string & note, Duration duration)
{
	std::string result = "{" + name(command) + "}\n\n" + commandText(command, "description");
	if(values)
	{
		result += "\n\n" + text(command, "now", *values);
		if(const auto resistance = ironDisciplineLine(*values); !resistance.empty())
			result += "\n" + resistance;
		if(heroCommands::isStance(command))
			result += "\n" + price(text(command, "nowPrice", {values->pricePercent, 0, 0}));
	}
	if(!note.empty())
		result += "\n\n" + note;
	return duration == Duration::NOTED ? result
		: result + "\n\n{" + text(heroCommands::isStance(command) ? "stanceDuration" : "orderDuration") + "}";
}

std::string inForce(HeroCommand stance, const heroCommands::CommandValues & values)
{
	const auto resistance = ironDisciplineLine(values);
	return text(stance, "inForce", values) + (resistance.empty() ? "" : " " + resistance + ".");
}
}
