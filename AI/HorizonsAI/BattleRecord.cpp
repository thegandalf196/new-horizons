/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleRecord.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"

namespace horizons
{
void BattleRecord::start(const BattleID & battle, BattleSide side, const CCreatureSet * army, const CGHeroInstance * hero,
	const std::optional<Projection> & projection)
{
	Fight fight;
	fight.side = side;
	fight.hero = hero ? hero->id : ObjectInstanceID::NONE;
	fight.strength = army ? static_cast<double>(army->getArmyStrength()) : 0;
	if(projection && projection->hero == fight.hero && side == BattleSide::ATTACKER)
		fight.projection = projection;
	fights[battle] = fight;
}

void BattleRecord::end(const BattleID & battle, const BattleResult & result, PlayerColor player, int day)
{
	const auto entry = fights.extract(battle);
	if(!entry || (entry.mapped().side != BattleSide::ATTACKER && entry.mapped().side != BattleSide::DEFENDER))
		return;
	const auto & fight = entry.mapped();
	double loss = 0;
	for(const auto & [creature, count] : result.casualties[fight.side])
		loss += static_cast<double>(count) * creature.toCreature()->getAIValue();
	const bool won = result.winner == fight.side;
	// A beaten hero that fled or surrendered can be hired again; one that fought to the end is gone.
	const char * fate = fight.hero == ObjectInstanceID::NONE ? "none" : won ? "survived"
		: result.result == EBattleResult::NORMAL ? "lost" : "escaped";
	const auto projected = fight.projection ? std::to_string(static_cast<int64_t>(fight.projection->loss)) : std::string("none");
	logAi->debug("HorizonsAI battle player %s day %d hero %d objective %d strength %.0f projected loss %s actual loss %.0f %s hero %s",
		player.toString(), day, fight.hero.getNum(), fight.projection ? fight.projection->objective.getNum() : -1,
		fight.strength, projected, loss, won ? "won" : "beaten", fate);
}
}
