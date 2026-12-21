/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleImmortalFleshPresentation.h"
#include "../CGameHandler.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/BeastAbility.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/texts/MetaString.h"

namespace battleImmortalFleshPresentation
{
namespace
{
void watchHits(const CGameState & state, BattleID battleID, const std::vector<BattleStackAttacked> & hits, std::vector<Watched> & into)
{
	const auto * battle = state.getBattle(battleID);
	if(!battle)
		return;
	for(const auto & hit : hits)
	{
		if(hit.damageAmount <= 0)
			continue;
		const auto * unit = battle->battleGetStackByID(hit.stackAttacked, false);
		if(!unit || !unit->alive() || !beastAbility::has(*unit, beastAbility::Ability::IMMORTAL_FLESH))
			continue;
		const auto found = std::find_if(into.begin(), into.end(), [&hit](const Watched & w) { return w.unit == hit.stackAttacked; });
		if(found != into.end())
			found->damage += hit.damageAmount; // one packet, one effect per stack
		else
			into.push_back({battleID, hit.stackAttacked, unit->getAvailableHealth(), hit.damageAmount});
	}
}
}

std::vector<Watched> watch(const CGameState & state, const CPackForClient & pack)
{
	std::vector<Watched> result;
	if(const auto * attack = dynamic_cast<const BattleAttack *>(&pack))
		watchHits(state, attack->battleID, attack->bsa, result);
	else if(const auto * injured = dynamic_cast<const StacksInjured *>(&pack))
		watchHits(state, injured->battleID, injured->stacks, result);
	return result;
}

void present(CGameHandler & handler, const std::vector<Watched> & watched)
{
	for(const auto & entry : watched)
	{
		const auto * battle = handler.gameState().getBattle(entry.battle);
		const auto * unit = battle ? battle->battleGetStackByID(entry.unit, false) : nullptr;
		if(!unit || !unit->alive())
			continue;
		const int64_t restored = unit->getAvailableHealth() - (entry.healthBefore - entry.damage);
		if(restored <= 0 || restored > unit->getMaxHealth())
			continue;

		BattleAnimationPlayed effect;
		effect.battleID = entry.battle;
		effect.animation = AnimationPath::builtin("NH_IMMORTAL_FLESH");
		effect.sound = AudioPath::builtin("DRAINLIF");
		effect.transparency = 0.5f;
		BattleAnimationPlayed::Target target;
		target.unitID = static_cast<int32_t>(entry.unit);
		target.tile = BattleHex::INVALID;
		effect.targets.push_back(target);
		handler.sendAndApply(effect);

		BattleLogMessage log;
		log.battleID = entry.battle;
		MetaString line;
		line.appendRawString(unit->getCount() == 1 ? "Immortal Flesh: %s regenerates " : "Immortal Flesh: %s regenerate ");
		unit->addNameReplacement(line, unit->getCount());
		line.appendNumber(restored);
		line.appendRawString(" Health.");
		log.lines.push_back(std::move(line));
		handler.sendAndApply(log);
	}
}
}
