/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsStaffbreaker.h"
#include "BattleInfo.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "../entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/PacksForClientBattle.h"

namespace newHorizonsStaffbreaker
{
namespace
{
bool combatSide(BattleSide side)
{
	return side == BattleSide::ATTACKER || side == BattleSide::DEFENDER;
}
}

bool countsAsHeroSpell(const BattleSpellCast & pack)
{
	return pack.castByHero && pack.activeCast && pack.casterStack < 0 && combatSide(pack.side)
		&& !pack.automaticHeroCast.automatic();
}

void recordAcceptedCast(BattleInfo & battle, const BattleSpellCast & pack)
{
	if(!countsAsHeroSpell(pack))
		return;
	const auto opposing = battle.otherSide(pack.side);
	const auto rules = newHorizonsHeroes::staffbreakerRules(battle.battleGetFightingHero(opposing));
	if(!rules)
		return;
	auto & state = battle.getSide(opposing).staffbreaker;
	if(state.stacks < rules->maximumStacks)
		++state.stacks;
}

int32_t orderEfficiencyBonusPercent(const CBattleInfoCallback & battle, BattleSide side)
{
	const auto current = readout(battle, side);
	return current ? current->totalPercent() : 0;
}

void consumeOnOrder(BattleInfo & battle, BattleSide side)
{
	if(combatSide(side))
		battle.getSide(side).staffbreaker.stacks = 0;
}

std::optional<Readout> readout(const CBattleInfoCallback & battle, BattleSide side)
{
	if(!combatSide(side) || !battle.getBattle())
		return std::nullopt;
	const auto * hero = battle.battleGetFightingHero(side);
	const auto rules = newHorizonsHeroes::staffbreakerRules(hero);
	if(!rules)
		return std::nullopt;
	const int stacks = std::min<int>(battle.getBattle()->getStaffbreakerStacks(side), rules->maximumStacks);
	return Readout{stacks, rules->maximumStacks, rules->percentPerStack(static_cast<int>(hero->level))};
}
}
