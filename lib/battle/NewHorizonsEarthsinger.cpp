/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsEarthsinger.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "CObstacleInstance.h"
#include "Unit.h"
#include "../bonuses/BonusList.h"
#include "../entities/hero/NewHorizonsConfluxSpellSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/SetStackEffect.h"
#include <vcmi/ServerCallback.h>
namespace newHorizonsEarthsinger
{
namespace
{
constexpr auto HOLD = "new-horizons:earthsinger:quicksand-hold";
}
bool isQuicksandHold(const Bonus * bonus)
{
	return bonus && bonus->type == BonusType::BIND_EFFECT
		&& bonus->source == BonusSource::SPELL_EFFECT && bonus->sid == BonusSourceID(SpellID(SpellID::QUICKSAND))
		&& bonus->statusIdentity == HOLD;
}
void trap(ServerCallback & server, const CBattleInfoCallback & battle,
	const SpellCreatedObstacle & obstacle, const battle::Unit & unit)
{
	const auto side = obstacle.casterSide;
	if(obstacle.ID != SpellID::QUICKSAND || !battle.getBattle() || !unit.alive() || unit.isGhost()
		|| unit.hasBonusOfType(BonusType::FLYING)
		|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)) return;
	const auto * hero = battle.getBattle()->getSideHero(side);
	const int rounds = newHorizonsHeroes::earthsingerQuicksandHoldRounds(hero);
	if(rounds <= 0) return;
	Bonus hold(BonusDuration::N_TURNS, BonusType::BIND_EFFECT, BonusSource::SPELL_EFFECT, 0,
		BonusSourceID(SpellID(SpellID::QUICKSAND)));
	hold.turnsRemain = rounds + 1;
	hold.statusIdentity = HOLD;
	hold.stacking = HOLD;
	hold.statusTags = {BonusStatusTag::DEBUFF, BonusStatusTag::NON_TRANSFERABLE};
	hold.spellCasterOwner = hero->getOwner();
	hold.description.appendRawString("Earthsinger: held by Quicksand");
	SetStackEffect packet;
	packet.battleID = battle.getBattle()->getBattleID();
	std::vector<Bonus> previous;
	const auto bindings = unit.getBonusesOfType(BonusType::BIND_EFFECT);
	for(const auto & bonus : *bindings)
		if(isQuicksandHold(bonus.get()))
		{
			hold.turnsRemain = std::max(hold.turnsRemain, bonus->turnsRemain);
			previous.push_back(*bonus);
		}
	if(!previous.empty()) packet.toRemove.emplace_back(unit.unitId(), std::move(previous));
	packet.toAdd.emplace_back(unit.unitId(), std::vector<Bonus>{hold});
	server.apply(packet);
}
}
