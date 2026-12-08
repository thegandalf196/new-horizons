/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ElementalNexusPacks.h"
#include "NetPackVisitor.h"

void SetElementalNexusMode::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitSetElementalNexusMode(*this);
}

void ChangeElementalNexusMode::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitChangeElementalNexusMode(*this);
}
