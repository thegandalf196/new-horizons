/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectPacks.h"
#include "NetPackVisitor.h"

void GovernorProjectChanged::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitGovernorProjectChanged(*this);
}

void CommissionGovernorProject::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitCommissionGovernorProject(*this);
}

void GovernorAllowanceSpent::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitGovernorAllowanceSpent(*this);
}
