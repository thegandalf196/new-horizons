/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <set>

class CCallback;

namespace horizons
{
class Strategy;

/// Sends one caravan with troops the leading hero lacks from a town or dwelling it is far from to the own
/// town it gets to soonest, or to a town they arrive in before the enemy that would take it.
/// `reserve` is the gold recruits leave untouched. Whether an order was sent.
DLL_LINKAGE bool sendCaravan(CCallback & cb, const Strategy & strategy, std::set<std::pair<ObjectInstanceID,int>> & attempts, int reserve);
/// The own town the leading hero gets to first, NONE when it gets to none.
DLL_LINKAGE ObjectInstanceID musterTown(CCallback & cb, const Strategy & strategy);
}
