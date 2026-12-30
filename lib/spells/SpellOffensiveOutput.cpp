/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsMetamagicEffects.h"
#include "CSpell.h"
#include "../battle/NewHorizonsElementalAttunement.h"
#include "../battle/Unit.h"
#include "../battle/CBattleInfoCallback.h"
#include "../json/JsonNode.h"
#include <cmath>
#include <stdexcept>

namespace newHorizonsMetamagic
{
int64_t outgoingDamageMagnitude(int64_t ordinary, const CastProfile * cast,
	const battle::Unit * recipient)
{
	if(!cast) return ordinary;
	return spellDamageOutput(ordinary, cast->perks, 0, cast->factionSpellDamageBonus);
}

CastProfile capturedOffensiveProfile(const JsonNode * captured)
{
	CastProfile result;
	if(!captured || !captured->isStruct()) return result;
	const auto field = captured->Struct().find("factionSpellDamageBonusPercent");
	if(field == captured->Struct().end()) return result;
	const auto & value = field->second;
	// Native descriptor parameters preserve the former script boundary's exact
	// integral doubles. Accept those captured scalars, never fractional values.
	if(!value.isNumber() || !std::isfinite(value.Float())
		|| (value.Float() != 0 && value.Float() != 15 && value.Float() != 25 && value.Float() != 40))
		throw std::runtime_error("Invalid captured faction spell damage contribution");
	const auto applied = captured->Struct().find("factionSpellDamageCapturedInMagnitude");
	if(applied != captured->Struct().end())
	{
		if(!applied->second.isBool())
			throw std::runtime_error("Invalid captured faction damage application marker");
		if(applied->second.Bool()) return result;
	}
	result.factionSpellDamageBonus = static_cast<int32_t>(value.Integer());
	return result;
}

int64_t deferredSpellDamage(int64_t ordinary, const JsonNode * captured, const DamageAuthor author,
	const CBattleInfoCallback & battle, const battle::Unit * recipient, PlayerColor spellOwner, bool resolvedByMagicResistance, bool bonusesCounted)
{
	if(bonusesCounted)
		return spellDamage(ordinary, nullptr, author, battle, recipient, spellOwner, true, resolvedByMagicResistance, true);
	auto profile = capturedOffensiveProfile(captured);
	if(profile.factionSpellDamageBonus == 0)
		return spellDamage(ordinary, nullptr, author, battle, recipient, spellOwner, true, resolvedByMagicResistance);
	profile.heroSide = battle.playerToSide(spellOwner);
	if(profile.heroSide != BattleSide::ATTACKER && profile.heroSide != BattleSide::DEFENDER)
		throw std::runtime_error("Captured offensive spell damage requires an owning hero side");
	return spellDamage(ordinary, &profile, author, battle, recipient, spellOwner, true, resolvedByMagicResistance);
}

int32_t factionSpellDamagePreviewPercent(const CGHeroInstance & hero, const CSpell & spell, const JsonNode & rules)
{
	return newHorizonsElementalAttunement::spellDamageBonusPercent(
		newHorizonsElementalAttunement::captureProfile(&hero), rules, spell.getId());
}

int64_t factionSpellDamagePreview(int64_t ordinary,
	const CGHeroInstance & hero, const CSpell & spell, const JsonNode & rules)
{
	CastProfile cast;
	cast.factionSpellDamageBonus = factionSpellDamagePreviewPercent(hero, spell, rules);
	return outgoingDamageMagnitude(ordinary, &cast, nullptr);
}
}
