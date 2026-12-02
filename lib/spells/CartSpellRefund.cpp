/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CartSpellRefund.h"
#include "../battle/NewHorizonsCartEffects.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/PacksForClientBattle.h"
#include "../networkPacks/PacksForClient.h"
#include <vcmi/ServerCallback.h>

namespace newHorizonsCartEffects
{
void refundPaidSpell(ServerCallback & server, const CBattleInfoCallback & battle,
	const CGHeroInstance & hero, BattleSide side, int paid, int normalBefore,
	int bufferBefore, int temporaryBefore, int64_t preCastBalance)
{
	if(paid <= 0 || !equipped(&hero, FactionID::TOWER)
		|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || battle.getBattle()->getSideHero(side) != &hero)
		return;
	auto receipt = battle.getBattle()->getCartEffectState(side);
	const int round = battle.battleGetRound();
	if(receipt.capacitorRound != round)
		receipt.capacitorRound = round;
	else if(supplyLine(&hero) && receipt.supplyLineCapacitorRound != round)
		receipt.supplyLineCapacitorRound = round;
	else
		return;
	BattleCartEffectStateChanged consumed;
	consumed.battleID = battle.getBattle()->getBattleID();
	consumed.side = side;
	consumed.state = std::move(receipt);
	server.apply(consumed);
	const int normalSpent = std::max(0, normalBefore - hero.getNormalSpellPoints());
	const int bufferSpent = std::max(0, bufferBefore - hero.getBufferSpellPoints());
	const int temporarySpent = std::max(0, temporaryBefore - battle.getBattle()->getTemporaryBufferRemaining(side));
	const int permanentSpent = std::max(0, bufferSpent - temporarySpent);
	const int64_t netSpent = std::min<int64_t>(paid, int64_t{normalSpent} + permanentSpent + temporarySpent);
	int left = static_cast<int>(std::min<int64_t>({capacitorLimit(cartScaling(&hero)), netSpent / 2,
		std::max<int64_t>(0, preCastBalance - hero.getManaAvailable())}));
	const int temporary = std::min(left, temporarySpent);
	left -= temporary;
	const int permanent = std::min(left, permanentSpent);
	left -= permanent;
	const int normal = std::min(left, normalSpent);
	if(normal == 0 && permanent == 0 && temporary == 0) return;
	SetMana refunded;
	refunded.hid = hero.id;
	refunded.setOperation(SetMana::Operation::REFUND_HERO_LUCK, normal, permanent, temporary);
	server.apply(refunded);
}
}
