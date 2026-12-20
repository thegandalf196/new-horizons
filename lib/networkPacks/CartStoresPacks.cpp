/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CartStoresPacks.h"
#include "NetPackVisitor.h"
void SetCartStores::visitTyped(ICPackVisitor & visitor)
{
	visitor.visitSetCartStores(*this);
}
