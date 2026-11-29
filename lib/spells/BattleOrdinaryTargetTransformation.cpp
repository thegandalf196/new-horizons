/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleSpellMechanics.h"
#include "CSpell.h"
#include "../entities/hero/NewHorizonsFortressSpecialties.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/Unit.h"
#include <set>
namespace spells
{
int32_t BattleSpellMechanics::getFrailtyRecipientMultiplierBasisPoints(const battle::Unit * recipient) const
{
	return witheringHexPrimary >= 0 && recipient && recipient->unitId() != static_cast<uint32_t>(witheringHexPrimary) ? 5000 : 10000;
}

Target BattleSpellMechanics::transformOrdinarySpellTarget(const Target & aimPoint) const
{
	witheringHexPrimary = -1;
	const auto * fortress = newHorizonsHeroes::fortressRules(getHeroCaster(), "core:mirlanda");
	if(fortress && fortress->witheringHex && isGenuineHeroCast()
		&& owner->getJsonKey() == "new-horizons:frailty" && aimPoint.size() == 1)
	{
		const auto * primary = aimPoint.front().unitValue;
		if(!primary && aimPoint.front().hexValue.isValid()) primary = battle()->battleGetUnitByPos(aimPoint.front().hexValue, true);
		if(primary)
		{
			witheringHexPrimary = primary->unitId();
			Target expanded{Destination(primary)};
			std::set<uint32_t> seen{primary->unitId()};
			for(const auto * adjacent : battle()->battleAdjacentUnits(primary))
				if(adjacent->alive() && !adjacent->isGhost() && !ownerMatches(adjacent, true) && seen.insert(adjacent->unitId()).second)
					expanded.emplace_back(adjacent);
			return expanded;
		}
	}
	Target spellTarget;
	if(aimPoint.empty())
	{
		logGlobal->error("Aimed spell cast with no destination.");
	}
	else
	{
		const Destination & primary = aimPoint.at(0);
		BattleHex aimPointHex = primary.hexValue;

		//transform primary spell target with spell range (if it`s valid), leave anything else to effects

		if(aimPointHex.isValid())
		{
			auto spellRange = spellRangeInHexes(aimPointHex);
			const auto targetTypes = getTargetTypes();
			// A single-hex creature spell must retain an explicitly selected unit.
			// Resolving it again by hex can redirect resurrection to another corpse.
			if(primary.unitValue && !targetTypes.empty() && targetTypes.front() == AimType::CREATURE
				&& spellRange.size() == 1 && spellRange.front() == aimPointHex)
			{
				const auto * selected = battle()->battleGetUnitByID(primary.unitValue->unitId());
				// Resolve through this battle: an AI aim may reference the live unit,
				// while its projected state has already changed. Never fall back by hex.
				spellTarget.push_back(selected ? Destination(selected) : Destination(BattleHex::INVALID));
			}
			else
				for(const auto & hex : spellRange)
					spellTarget.push_back(Destination(hex));
		}
	}

	if(spellTarget.empty())
		spellTarget.push_back(Destination(BattleHex::INVALID));

	return spellTarget;
}

}
