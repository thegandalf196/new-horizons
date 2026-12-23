/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NeutralArmyPacks.h"
#include "NetPackVisitor.h"

void InspectNeutralArmy::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitInspectNeutralArmy(*this);
}
