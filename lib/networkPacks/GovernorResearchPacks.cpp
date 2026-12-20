/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "GovernorResearchPacks.h"
#include "NetPackVisitor.h"

void GovernorResearchChanged::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitGovernorResearchChanged(*this);
}

void CommissionGovernorResearch::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitCommissionGovernorResearch(*this);
}
