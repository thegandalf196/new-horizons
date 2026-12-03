/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CaravanPacks.h"
#include "NetPackVisitor.h"

void CaravanCommand::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitCaravanCommand(*this);
}

void CaravanUpdate::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitCaravanUpdate(*this);
}
