/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/Destination.h"

#include <optional>

class CGHeroInstance;
class CPlayerBattleCallback;
class CSpell;
class CStack;
namespace spells { class BattleCast; class Mechanics; }

namespace horizonsCombat
{
class RoundOutlook;

/// Everything a forecast may ask about one considered hero cast.
struct SpellQuestion
{
	const CPlayerBattleCallback & battle;
	const CStack & actor;
	const CGHeroInstance & hero;
	const CSpell & spell;
	const RoundOutlook & outlook;
	const spells::Mechanics & mechanics;
	const battle::Target & aim;
	/// The strength the spell book shows this hero: a percentage, hit points or rounds, as the spell reads.
	double shown;
};

/// True when the forecast table describes the spell.
bool hasForecast(const CSpell & spell);
double shownStrength(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const CSpell & spell);
/// Army value the cast is expected to win for the caster's side; negative when it harms it.
double spellForecast(const SpellQuestion & question);
/// The share of a hostile magical effect that lands on the unit after its Magic Resistance.
double effectShareLanding(const CPlayerBattleCallback & battle, const spells::Mechanics & mechanics, const battle::Unit & unit);
}
