/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

VCMI_LIB_NAMESPACE_BEGIN
class CBattleInfoCallback;
class CStack;
namespace battle { class Unit; }
VCMI_LIB_NAMESPACE_END
class CGameHandler;

/// Living Stone (Handling of Hazardous Beasts, Advanced): when a Basilisk's gaze petrifies a
/// living stack, part of it dies at once and leaves no remains. The count is the shared rule
/// in hazardousBeasts::livingStoneKills; the engagement walk lands the same count.
namespace battleLivingStone
{
void afterPetrify(CGameHandler & game, const CBattleInfoCallback & battle, const battle::Unit & basilisks, const CStack & target);
}
