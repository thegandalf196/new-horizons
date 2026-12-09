/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleUnitTurnReason.h"
#include <cstdint>
class CGameHandler;
class CBattleInfoCallback;
struct BattleAttack;
namespace battle { class Unit; }
/// Lifecycle of the Shaman's Yurt tonic on its recipient.
namespace newHorizonsEquipment
{
void beginTentRecipientActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & patient, BattleUnitTurnReason reason);
void completeTentRecipientActivation(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & patient, bool waiting);
void expireTentOutgoingAtRoundEnd(CGameHandler & handler, const CBattleInfoCallback & battle);
/// After the attacker's own melee strike: the first one that removes HP from its
/// target spends an armed tonic and restores its share, wounds first, then casualties.
void resolveTentTonic(CGameHandler & handler, const CBattleInfoCallback & battle,
	const battle::Unit & attacker, uint32_t target, const BattleAttack & strike);
}
