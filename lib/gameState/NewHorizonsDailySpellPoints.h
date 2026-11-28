/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CGameState;
class ICPackVisitor;
struct NewTurn;
namespace newHorizonsDailySpellPoints
{
/// Apply captured Nagash recovery once after expiry, replacing older prequoted entries.
void apply(CGameState & state, NewTurn & pack, ICPackVisitor & visitor);
}
