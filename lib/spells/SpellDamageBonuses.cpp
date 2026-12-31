/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellDamageBonuses.h"
#include "CSpell.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsMetamagicEffects.h"
#include "ObstacleCasterProxy.h"
#include "../json/JsonNode.h"
#include "../mapObjects/CGHeroInstance.h"
#include <cmath>
#include <limits>

namespace newHorizonsSpellDamage
{
bool bonusesAdd(const JsonNode & rules)
{
	return newHorizonsMagic::rulesActive(rules) && rules["spellDamageBonusesCombine"].isString()
		&& rules["spellDamageBonusesCombine"].String() == "add";
}

PowerBonuses powerBonuses(const JsonNode & rules, const int32_t coefficientBasisPoints,
	const int32_t perkPercent, const int32_t empowerPercent, const int32_t specialtyPercent)
{
	if(bonusesAdd(rules))
		return {coefficientBasisPoints + 100 * (perkPercent + empowerPercent + specialtyPercent), 0, 0};
	return {coefficientBasisPoints * (100 + perkPercent) / 100, empowerPercent, specialtyPercent};
}

std::optional<HitBonuses> hitBonuses(const JsonNode & rules, const spells::Caster * caster,
	const int64_t counted, const int32_t basisPoints)
{
	if(!caster || !caster->getHeroCaster() || !bonusesAdd(rules))
		return std::nullopt;
	const auto * obstacle = dynamic_cast<const spells::ObstacleCasterProxy *>(caster);
	if(obstacle && !obstacle->sourceObstacle().damageSnapshot)
		return std::nullopt; // A moat and the like: terrain, not the damage of a cast.
	return HitBonuses{counted, basisPoints};
}

int64_t storedCounted(const JsonNode & captured)
{
	if(!captured.isStruct())
		return 0;
	const auto found = captured.Struct().find(CAPTURED_COUNTED);
	if(found == captured.Struct().end() || !found->second.isNumber())
		return 0;
	const double value = found->second.Float();
	return std::isfinite(value) && value > 0 && value < static_cast<double>(std::numeric_limits<int64_t>::max())
		? static_cast<int64_t>(value) : 0;
}

std::optional<HitBonuses> storedHitBonuses(const JsonNode & rules, const spells::Caster * caster, const JsonNode * captured)
{
	if(!bonusesAdd(rules))
		return std::nullopt;
	return hitBonuses(rules, caster, captured ? storedCounted(*captured) : 0,
		100 * newHorizonsMetamagic::capturedOffensiveProfile(captured).factionSpellDamageBonus);
}

std::optional<HitBonuses> previewBonuses(const JsonNode & rules, const CGHeroInstance & hero, const CSpell & spell,
	const int64_t counted)
{
	if(!bonusesAdd(rules))
		return std::nullopt;
	return hitBonuses(rules, &hero, counted, 100 * newHorizonsMetamagic::factionSpellDamagePreviewPercent(hero, spell, rules));
}

int64_t previewDamage(const CGHeroInstance & hero, const CSpell & spell, const int64_t raw,
	const std::optional<HitBonuses> & added, const int32_t finalMultiplierPercent)
{
	return spell.adjustRawDamage(&hero, nullptr, raw, 0, 0, finalMultiplierPercent, false, false, true, 0, {}, nullptr,
		added ? &*added : nullptr);
}

int32_t wholeDamagePercent(const CSpell & spell, const spells::Caster & caster, const battle::Unit * target)
{
	const auto * hero = caster.getHeroCaster();
	if(!hero)
		return 0;
	// The damage that an obstacle keeps already holds the hero's bonuses to the spell, except those to its element.
	int32_t result = dynamic_cast<const spells::ObstacleCasterProxy *>(&caster) ? 0 : hero->getSpellBonusPercent(&spell, target);
	if(spell.isMagical() && spell.isDamage())
		result += caster.getElementalSpellDamageBonus(spell.getDamageElement());
	return result;
}

int64_t increased(const int64_t raw, const HitBonuses & bonuses)
{
	if(raw <= 0 || bonuses.basisPoints == 0)
		return raw;
	const int64_t listed = raw - std::clamp<int64_t>(bonuses.counted, 0, raw);
	const int64_t whole = listed / BASIS_POINTS;
	const int64_t change = bonuses.basisPoints;
	if(whole > std::numeric_limits<int64_t>::max() / 2 / std::max<int64_t>(1, std::abs(change)))
		return change > 0 ? std::numeric_limits<int64_t>::max() : 0;
	const int64_t added = whole * change + listed % BASIS_POINTS * change / BASIS_POINTS;
	if(added > std::numeric_limits<int64_t>::max() - raw)
		return std::numeric_limits<int64_t>::max();
	return std::max<int64_t>(0, raw + added);
}
}
