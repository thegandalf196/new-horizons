/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CGameHandler;
class PlayerColor;

/// On the first day of a week, one message for all that the flagged structures of a player delivered at dawn.
void reportWeeklyDeliveries(CGameHandler & handler, PlayerColor player);
