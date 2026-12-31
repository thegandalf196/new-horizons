/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroOrderRecipients.h"
#include "CBattleInfoCallback.h"
#include "HeroCommand.h"
#include "IBattleState.h"
#include "NewHorizonsCombatSkills.h"
#include "Unit.h"
#include <algorithm>
namespace heroCommands
{
std::vector<uint32_t> recipientIds(const CBattleInfoCallback & battle,
	BattleSide side, const HeroOrderState & order)
{
	std::vector<uint32_t> result;
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		|| !battle.getBattle()
		|| !heroCommands::isCanonicalRules(battle.getBattle()->getHeroCommandRules())
		|| !heroCommands::isActive(order.command)
		|| order.issuedRound != battle.battleGetRound())
		return result;
	const auto owner = battle.sideToPlayer(side);
	for(const auto * unit : battle.battleGetAllUnits(false))
	{
		if(!unit || !unit->alive() || unit->isGhost()
			|| battle.battleGetOwner(unit) != owner
			|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(unit))
			continue;
		// Focus Fire helps everyone who attacks the marked enemy; a stance is for the whole army, though Hold
		// the Line and Volley take in only the stacks that were there when the round began.
		const bool covered = order.covers(unit->unitId())
			&& (!needsUnmovedStack(order.command) || order.anchorFor(unit->unitId()));
		if(covered)
			result.push_back(unit->unitId());
	}
	std::sort(result.begin(), result.end());
	result.erase(std::unique(result.begin(), result.end()), result.end());
	return result;
}

}
