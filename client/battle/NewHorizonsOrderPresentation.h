/*
 * NewHorizonsOrderPresentation.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/battle/HeroCommandRules.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsWarfare.h"
#include "NewHorizonsBattleStatus.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include <array>
#include <cstdlib>
#include <string>
#include <vector>

namespace newHorizonsOrderPresentation
{
struct CommandDisplay
{
	HeroCommand command;
	const char * image;
	const char * name;
	const char * description;
	const char * summary;
};
inline const std::array<CommandDisplay, 8> commandDisplays = {{
	{HeroCommand::HOLD_THE_LINE, "NH_holdTheLine_button", "Hold the Line", "Stance. Friendly stacks gain Melee and Ranged Resistance while they stand where the round began for them. The army deals less damage. Iron Discipline also grants Magic Resistance.", "Stacks that hold position gain Melee and Ranged Resistance; the army deals less damage."},
	{HeroCommand::PRESS_THE_ATTACK, "NH_charge_button", "Press the Attack", "Stance. Melee attacks of friendly stacks deal more damage. The army takes more physical damage. Retaliations gain nothing.", "Melee attacks deal more damage; the army takes more physical damage."},
	{HeroCommand::SPREAD_OUT, "NH_protect_button", "Spread Out", "Stance. Friendly stacks take less damage from shots and hero spells, and more from melee attacks.", "The army takes less damage from shots and hero spells, and more from melee attacks."},
	{HeroCommand::VOLLEY, "NH_flank_button", "Volley", "Stance. Friendly shooters deal more damage with shots while they stand where the round began for them. The army takes more damage from shots and hero spells.", "Shooters that hold position deal more damage; the army takes more from shots and hero spells."},
	{HeroCommand::SECOND_WIND, "NH_secondWind_button", "Second Wind", "Choose a friendly stack that already completed its normal activation for an additional activation at reduced direct damage. The same stack cannot receive it two rounds in a row.", "Give a friendly stack that finished its normal activation another activation with reduced direct damage."},
	{HeroCommand::FOCUS_FIRE, "NH_focusFire_button", "Focus Fire", "Choose one enemy stack. Friendly attacks deal more damage to it this round; shooters also reduce range and obstacle penalties.", "Choose an enemy stack; friendly attacks deal more damage to it this round."},
	{HeroCommand::FEINT, "NH_feint_button", "Feint", "Choose one friendly stack. Its attacks are not retaliated and deal more damage this round.", "Choose a friendly stack; its attacks are not retaliated and deal more damage this round."},
	{HeroCommand::STAND_READY, "NH_brace_button", "Stand Ready", "Choose one friendly stack. This round it strikes first whenever an enemy attacks it in melee.", "Choose a friendly stack; it strikes first when attacked in melee this round."}
}};

inline const CommandDisplay & commandDisplay(HeroCommand command)
{
	for(const auto & display : commandDisplays)
		if(display.command == command)
			return display;
	return commandDisplays.front();
}

inline std::vector<CommandDisplay> visibleCommandDisplays(const JsonNode * rules)
{
	std::vector<CommandDisplay> result;
	for(const auto & display : commandDisplays)
	{
		if(rules ? heroCommands::supportedByRules(*rules, display.command) : heroCommands::isIssuable(display.command))
			result.push_back(display);
	}
	return result;
}

inline bool isTargeted(HeroCommand command)
{
	return heroCommands::needsTarget(command);
}

inline std::string unavailableOrderReason(const CPlayerBattleCallback & callback, BattleSide side,
	HeroCommand command, bool hasTargets)
{
	if(heroCommands::isStance(command) && callback.battleGetStance(side) == command)
		return "This stance is already in force.";
	if(isTargeted(command))
		return hasTargets ? "No available target meets this Order's requirements."
			: "No legal targets are available right now.";
	return "It cannot be chosen right now.";
}

inline std::string basisPointPercentText(int basisPoints)
{
	const int absolute = std::abs(basisPoints);
	std::string result = basisPoints > 0 ? "+" : (basisPoints < 0 ? "-" : "");
	result += std::to_string(absolute / 100);
	const int remainder = absolute % 100;
	if(remainder != 0)
	{
		result += ".";
		if(remainder < 10)
			result += "0";
		result += std::to_string(remainder);
		if(result.back() == '0')
			result.pop_back();
	}
	return result + "%";
}

inline std::string commandName(HeroCommand command)
{
	return !heroCommands::isActive(command) ? "None" : commandDisplay(command).name;
}

inline std::string activeOrderReadback(const CPlayerBattleCallback & callback, BattleSide side, HeroCommand order)
{
	std::string readback = "A stance stays until you choose another one. An Order lasts for this round.";
	const auto activeOrders = callback.battleGetHeroOrderStates(side);
	if(!activeOrders.empty())
		readback.clear();
	for(const auto & activeOrder : activeOrders)
	{
		const auto * active = &activeOrder;
		if(!readback.empty())
			readback += "\n";
		readback += (heroCommands::isStance(active->command) ? "Stance: " : "Order: ") + commandName(active->command) + " (round " + std::to_string(active->issuedRound) + ")";
		if(active->command == HeroCommand::HOLD_THE_LINE)
		{
			readback += " | anchored stacks: " + std::to_string(active->anchors.size());
			if(active->holdMagicalReductionBasisPoints > 0)
				readback += " | magical taken " + basisPointPercentText(
					-static_cast<int>(active->holdMagicalReductionBasisPoints));
		}
		else if(active->command == HeroCommand::FOCUS_FIRE)
			readback += " | target " + std::to_string(active->primaryTargetUnitId);
		else if(active->command == HeroCommand::SECOND_WIND)
			readback += " | stack " + std::to_string(active->primaryTargetUnitId)
				+ (active->secondWindActive ? " | extra activation active" : " | pending activation");
	}
	if(activeOrders.empty() && order != HeroCommand::NONE)
		readback = "Active Order: " + commandName(order) + ". Targeted effects remain subject to current unit state.";
	if(activeOrders.size() > 1)
	{
		// Keep the fixed-height readback economical; detailed recipient effects
		// remain available on the stack's individual Order indicators.
		readback = "Active Orders: ";
		for(size_t index = 0; index < activeOrders.size(); ++index)
		{
			if(index != 0)
				readback += ", ";
			readback += commandName(activeOrders[index].command);
		}
	}
	return readback;
}

/// What the command gives this army now, and what a stance costs it.
inline std::string commandEffects(const CPlayerBattleCallback & callback, BattleSide side, HeroCommand command)
{
	const auto values = callback.battleGetCommandValues(side, command);
	if(!values)
		return {};
	std::string result = std::to_string(values->percent) + "%";
	if(heroCommands::isStance(command))
		result += "\nPrice " + std::to_string(values->pricePercent) + "%";
	return result;
}
}
