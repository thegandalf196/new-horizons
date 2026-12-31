/*
 * NewHorizonsOrderPresentation.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/battle/HeroCommandRules.h"
#include "../../lib/filesystem/ResourcePath.h"

#include <array>
#include <optional>
#include <string>

/// Names, icons and player texts of the stances and Orders. Numbers always come from the
/// battle's own query; the texts only say what they mean.
namespace newHorizonsOrderPresentation
{
/// The order of the first row of the Orders window and of the opening stances of a hero.
inline constexpr std::array shownStances = {
	HeroCommand::HOLD_THE_LINE, HeroCommand::SPREAD_OUT, HeroCommand::PRESS_THE_ATTACK, HeroCommand::VOLLEY};
inline constexpr std::array shownOrders = {
	HeroCommand::SECOND_WIND, HeroCommand::FOCUS_FIRE, HeroCommand::FEINT, HeroCommand::STAND_READY};

/// Four frames of 64x64 pixels: normal, pressed, disabled, highlighted.
AnimationPath icon(HeroCommand command);

/// `new-horizons.combat.orders.<name>` in the player's language.
std::string text(const std::string & name);
/// The same with its number filled in, for a text of this command.
std::string text(HeroCommand command, const std::string & part, const heroCommands::CommandValues & values);
std::string name(HeroCommand command);
/// A name for one line of the narrow panel under a hero in battle.
std::string shortName(HeroCommand command);

/// What a tile shows: the gain, and for a stance its price in its own colour.
std::string tile(HeroCommand command, const heroCommands::CommandValues & values);
/// One line for the status bar.
std::string hover(HeroCommand command, const std::optional<heroCommands::CommandValues> & values);
/// Whether the last line of a help text tells how long the command lasts, or the note already does.
enum class Duration { USUAL, NOTED };
/// The right-click text; without values (a hidden enemy hero) it explains the rule only.
std::string help(HeroCommand command, const std::optional<heroCommands::CommandValues> & values,
	const std::string & note = {}, Duration duration = Duration::USUAL);
/// What the stance in force does, for the box of the Orders window.
std::string inForce(HeroCommand stance, const heroCommands::CommandValues & values);
}
