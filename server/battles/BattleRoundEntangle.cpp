/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleRoundEntangle.h"
#include "../CGameHandler.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/modding/ModScope.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"

namespace battleRoundEntangle
{
namespace
{
/// The highest Speed; among equals the stack worth most, then the one that came to the battle first.
/// A stack that cannot walk anyway, for example because it is held already, is left out.
const battle::Unit * fastestWalker(const CBattleInfoCallback & battle, const CGHeroInstance & hero, const spells::Mechanics & entangle)
{
	const battle::Unit * result = nullptr;
	const auto rank = [](const battle::Unit & unit)
	{
		return std::make_tuple(int64_t{unit.getMovementRange(0)},
			int64_t{unit.unitType()->getAIValue()} * unit.getCount(), -int64_t{unit.unitId()});
	};
	for(const auto * unit : battle.battleAliveUnits())
	{
		if(unit->isGhost() || unit->isTurret() || unit->hasBonusOfType(BonusType::SIEGE_WEAPON) || unit->hasBonusOfType(BonusType::FLYING)
			|| battle.battleGetOwner(unit) == hero.getOwner() || unit->getMovementRange(0) == 0)
			continue;
		if(!entangle.isReceptive(unit) || !entangle.canBeCastAt(spells::Target{spells::Destination(unit)}))
			continue;
		if(!result || rank(*unit) > rank(*result))
			result = unit;
	}
	return result;
}
}

void beginRound(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	const auto id = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "spell", "new-horizons:entangle", true);
	if(!id)
		return;
	const auto * spell = SpellID(*id).toSpell();
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto * hero = battle.battleGetFightingHero(side);
		const int rounds = hero ? hero->valOfBonuses(BonusType::ROUND_ENTANGLE) : 0;
		if(rounds <= 0)
			continue;
		spells::BattleCast cast(&battle, hero, spells::Mode::PASSIVE, spell);
		cast.setExactEffectDuration(rounds);
		const auto mechanics = spell->battleMechanics(&cast);
		if(const auto * target = fastestWalker(battle, *hero, *mechanics))
			cast.castIfPossible(handler.spellcastEnvironment(), spells::Target{spells::Destination(target)});
	}
}
}
