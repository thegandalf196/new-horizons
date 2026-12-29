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
constexpr char VETERAN_COMMANDER_PERK[] = "new-horizons:command.veteranCommander";
constexpr char DOUBLE_COMMAND_PERK[] = "new-horizons:command.doubleCommand";
constexpr int VETERAN_COMMANDER_EFFICIENCY_BONUS_PERCENT = 25;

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

int leadershipEfficiencyPercent(const CGHeroInstance & hero,
	int divineMandateEfficiencyBonusPercent)
{
	if(newHorizonsWarfare::enabled(&hero))
		return efficiencyPercent(hero) + std::clamp(divineMandateEfficiencyBonusPercent, 0, 2000);
	const int veteranCommanderBonus = hero.hasActivePerk(COMMAND_SKILL, VETERAN_COMMANDER_PERK)
		? VETERAN_COMMANDER_EFFICIENCY_BONUS_PERCENT : 0;
	return efficiencyPercent(hero) + std::clamp(divineMandateEfficiencyBonusPercent, 0, newHorizonsCommand::usesPerkRules(&hero) ? 60 : 15)
		+ veteranCommanderBonus;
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
