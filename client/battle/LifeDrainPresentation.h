/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <string>
class CBattleInfoCallback;
class CGHeroInstance;
class CSpell;
namespace battle { class Unit; }
namespace lifeDrainPresentation
{
std::string pairPreview(const CBattleInfoCallback & battle, const CGHeroInstance * hero,
	const CSpell * spell, const battle::Unit * enemy, const battle::Unit * friendly);
}
