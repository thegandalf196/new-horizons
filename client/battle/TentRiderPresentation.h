/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <string>
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace tentRiderPresentation
{
std::string preview(const CBattleInfoCallback & battle, const battle::Unit * healer,
	const battle::Unit * patient, int lineWidth);
}
