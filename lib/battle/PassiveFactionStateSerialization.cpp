/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleInfo.h"
#include "SideInBattle.h"
#include "PhysicalPoisonSpellOrigin.h"
#include "../CStack.h"

void SideInBattle::validatePassiveFactionSerialization() const
{
	if(passiveDivineMandateUses > 5)
		throw std::runtime_error("Invalid passive Divine Mandate use count");
	bool temporaryGate = false;
	for(const auto & gate : pendingDemonicGates)
	{
		gate.validate();
		temporaryGate = temporaryGate || gate.temporary;
	}
	for(const auto & stack : gatedDemonicStacks)
	{
		stack.validate();
		temporaryGate = temporaryGate || stack.temporary;
	}
}
void BattleInfo::validatePassiveFactionStateSerialization() const
{
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		getSide(side).validatePassiveFactionSerialization();
	for(const auto & stack : stacks)
		if(stack) battle::validatePhysicalPoisonSerialization(*stack);
}
