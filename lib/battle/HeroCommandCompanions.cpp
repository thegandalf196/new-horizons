/*
 * HeroCommandCompanions.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroCommand.h"
#include "NewHorizonsCommandResources.h"
#include "NewHorizonsWarfare.h"
#include "../callback/IGameInfoCallback.h"
#include "../IGameSettings.h"
#include "../mapObjects/CGHeroInstance.h"

namespace heroCommands
{
namespace
{
constexpr char COMMAND_SKILL[] = "new-horizons:command";
constexpr char DOUBLE_COMMAND_PERK[] = "new-horizons:command.doubleCommand";

}

int efficiencyPercent(const CGHeroInstance & hero)
{
	if(const auto warfare = newHorizonsWarfare::policy(&hero))
		return warfare->rankEfficiencyPercent[std::clamp(hero.getPerkSkillRank(COMMAND_SKILL), 0, 3)]
			+ (hero.hasActivePerk(COMMAND_SKILL, DOUBLE_COMMAND_PERK) ? warfare->masterCommanderEfficiencyBonusPercent : 0);
	return 100 + std::clamp(hero.getPerkSkillRank("new-horizons:command"), 0, 3) * 10
		+ (newHorizonsCommand::usesPerkRules(&hero)
			&& hero.hasActivePerk(COMMAND_SKILL, DOUBLE_COMMAND_PERK) ? 15 : 0);
}

bool hasDoubleCommand(const CGHeroInstance *)
{
	return false;
}

bool hasBattlePlan(const CGHeroInstance *)
{
	return false;
}
}
