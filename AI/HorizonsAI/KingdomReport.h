/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CCallback;

namespace horizons
{
class Strategy;

/// Writes the player's kingdom to the AI debug log: treasury, towns with what they could
/// build and recruit, heroes with movement and the troops each may still take in.
/// `moment` names the point of the turn ("start" or "end"). Costs nothing unless debug logging is on.
void reportKingdom(CCallback & cb, const char * moment);

/// Writes the enemies in sight, and for each hero in the field the danger where it stands. At the "start" of
/// a turn also where it could take its army: the nearest own town and the best other army, each with the days
/// to it and whether that place is safe with the hero. Costs nothing unless trace logging is on.
void reportExits(CCallback & cb, const Strategy & strategy, const char * moment);
}
