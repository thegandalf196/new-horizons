/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CCallback;

namespace horizons
{
/// Writes the player's kingdom to the AI debug log: treasury, towns with what they could
/// build and recruit, heroes with movement and the troops each may still take in.
/// `moment` names the point of the turn ("start" or "end"). Costs nothing unless debug logging is on.
void reportKingdom(CCallback & cb, const char * moment);
}
