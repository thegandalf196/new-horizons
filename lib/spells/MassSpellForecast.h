/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../battle/BattleSide.h"
#include "../constants/EntityIdentifiers.h"
#include "../constants/Enumerations.h"
#include <vcmi/spells/Magic.h>

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
class CSpell;
namespace spells { class Caster; }

/// What a damage spell that needs no target (Armageddon) would do to each
/// side, from the same per-stack projection the cast resolves.
struct MassSpellForecast
{
	int64_t enemyDamage = 0;
	int64_t enemyPerished = 0;
	int64_t ownDamage = 0;
	int64_t ownPerished = 0;
};

/// Empty for a spell that has a target to choose or deals no damage.
DLL_LINKAGE std::optional<MassSpellForecast> massSpellForecast(const CBattleInfoCallback & battle, const CSpell & spell,
	const spells::Caster & caster, spells::Mode mode, BattleSide casterSide);

VCMI_LIB_NAMESPACE_END
