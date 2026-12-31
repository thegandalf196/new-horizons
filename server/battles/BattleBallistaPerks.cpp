/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleBallistaPerks.h"
#include "BattleRangedFollowup.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsBallistaPerks.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/spells/CSpellHandler.h"

namespace battleBallistaPerks
{
namespace
{
using newHorizonsBallistaPerks::Perk;

void publishBallistaPerkState(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side,
	newHorizonsCartEffects::State state)
{
	BattleCartEffectStateChanged update;
	update.battleID = battle.getBattle()->getBattleID();
	update.side = side;
	update.state = std::move(state);
	handler.sendAndApply(update);
}

void logBallistaPerk(CGameHandler & handler, const CBattleInfoCallback & battle, const CGHeroInstance & hero, const std::string & text)
{
	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	MetaString line = MetaString::createFromTextID(hero.getNameTextID());
	line.appendRawString(text);
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}
}

void onBallistaHit(CGameHandler & handler, const CBattleInfoCallback & battle, const battle::Unit * ballista)
{
	const auto * hero = newHorizonsBallistaPerks::commander(battle, ballista);
	const bool manaBolts = newHorizonsBallistaPerks::hasPerk(hero, Perk::ManaBolts);
	const bool conduit = newHorizonsBallistaPerks::hasPerk(hero, Perk::SpellConduit);
	if(!manaBolts && !conduit)
		return;
	const auto side = ballista->unitSide();
	const int round = battle.battleGetRound();
	auto state = battle.getBattle()->getCartEffectState(side);
	if(state.ballistaHitRound == round)
		return;
	state.ballistaHitRound = round;
	if(conduit)
		state.conduitRound = round;
	publishBallistaPerkState(handler, battle, side, std::move(state));
	if(conduit)
		logBallistaPerk(handler, battle, *hero, "'s next spell this round costs "
			+ std::to_string(newHorizonsBallistaPerks::SPELL_CONDUIT_REDUCTION) + " less Mana (Spell Conduit).");
	if(manaBolts)
	{
		const auto before = hero->getNormalSpellPoints();
		handler.restoreSpellPoints(hero->id, newHorizonsBallistaPerks::manaBoltsRecovery(hero));
		const auto restored = hero->getNormalSpellPoints() - before;
		if(restored > 0)
			logBallistaPerk(handler, battle, *hero, " recovers " + std::to_string(restored) + " Mana from Mana Bolts.");
	}
}

void afterHeroSpell(CGameHandler & handler, const CBattleInfoCallback & battle, const CGHeroInstance & hero,
	const CSpell & spell, const battle::Unit * singleTarget, const FireBolt & fire)
{
	const auto side = battle.playerToSide(hero.getOwner());
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return;
	const int round = battle.battleGetRound();
	auto state = battle.getBattle()->getCartEffectState(side);
	if(state.conduitRound == round)
	{
		state.conduitRound = -1;
		publishBallistaPerkState(handler, battle, side, state);
	}
	const auto * target = singleTarget ? battle.battleGetUnitByID(singleTarget->unitId()) : nullptr;
	const auto * ballista = newHorizonsBallistaPerks::arcaneVolleyBallista(battle, hero, spell, target);
	const auto * ballistaStack = ballista ? battle.battleGetStackByID(ballista->unitId(), true) : nullptr;
	const auto * targetStack = target ? battle.battleGetStackByID(target->unitId(), true) : nullptr;
	if(!ballistaStack || !targetStack)
		return;
	state = battle.getBattle()->getCartEffectState(side);
	state.volleyRound = round;
	publishBallistaPerkState(handler, battle, side, std::move(state));
	logBallistaPerk(handler, battle, hero, "'s Ballista answers the spell with an Arcane Volley.");
	// The free bolt borrows the reduced-output follow-up stage; any pending
	// Master Gunner follow-up of the Ballista is restored afterwards.
	const int pending = ballistaStack->rangedFollowUpDamagePercent;
	battleRangedFollowup::publish(battle, handler, ballistaStack, newHorizonsBallistaPerks::ARCANE_VOLLEY_PERCENT);
	fire(ballistaStack, targetStack);
	battleRangedFollowup::publish(battle, handler, battle.battleGetUnitByID(ballistaStack->unitId()), pending);
}
}
