/*
 * NewHorizonsOrderIndicators.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once
#include "../../lib/battle/HeroCommand.h"

#include <string>
#include <vector>

class CStack;

namespace newHorizonsOrderIndicators
{
struct Indicator
{
	HeroCommand command = HeroCommand::NONE;
	std::string description;
};

/// The stance of the stack's army first, then the Orders of this round that were given to the stack or,
/// for Focus Fire, against it.
std::vector<Indicator> indicators(const CStack * stack);
}
