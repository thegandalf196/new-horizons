/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionProcessor.h"
#include "BattlePrimaryAftermathPublication.h"
#include "BattlePrimaryStrikeAftermath.h"
#include "BattleTentRiders.h"
#include "BattleAcademySpecialties.h"
#include "DreadCavalryAction.h"
#include "FrozenAttackResolution.h"
#include "NewHorizonsManaLeeches.h"
#include "../CGameHandler.h"
#include "../ServerSpellCastEnvironment.h"
#include "../../lib/CStack.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"

void BattleActionProcessor::publishPrimaryStrikeAftermath(const CBattleInfoCallback & battle,
	const CStack * attacker, const CStack * defender, const BattleAttack & bat,
	const battlePrimaryAftermathPublication::Prepared & prepared, dreadCavalryAction::Context * dreadCavalry)
{
	handlePetrifyingBlood(battle, attacker, bat);
	if(dreadCavalry && !bat.spellLike())
		dreadCavalryAction::observeKilled(battle, attacker, bat, *dreadCavalry);
	if(prepared.equipmentPoisonSpent && prepared.primary.equipment.poison > 0)
		*prepared.equipmentPoisonSpent = true;
	battlePrimaryStrikeAftermath::apply(*gameHandler, battle, prepared.primary);
	if(prepared.tentTonicStrike && defender)
		newHorizonsEquipment::resolveTentTonic(*gameHandler, battle, *attacker, defender->unitId(), bat);
	arcaneInspiration::publishReprisals(*gameHandler->spellEnv, battle, prepared.reprisals);
	// One event per native primary attack; collateral BSA entries never enter this hook.
	castDivineFury(battle, attacker, defender, prepared.divineFurySide, true, prepared.divineFuryUnderOrder);
	newHorizonsManaLeeches::apply(*gameHandler, prepared.manaLeech, prepared.manaLeechSequenceSpent);
	battleAcademySpecialties::markHardenedHits(*gameHandler, battle, bat.bsa);
	resolveFrozenAttack(*gameHandler, prepared.frozenContext, prepared.frozenResolution);
}
