/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleUnitTurnReason.h"
#include <cstdint>
class CGameHandler;
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace newHorizonsEquipment
{
void applyTentRider(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit * healer, const battle::Unit * patient);
void beginTentRecipientActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & patient, BattleUnitTurnReason reason);
void completeTentRecipientActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & patient, bool waiting);
void expireTentOutgoingAtRoundEnd(CGameHandler & handler, const CBattleInfoCallback & battle);
/// Select one chosen action; its innate multi-strikes retain the same Yurt target.
void beginTentChosenAttack(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & source, uint32_t target);
void completeTentPrimaryStrike(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & source);
}
