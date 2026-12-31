/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceMagic.h"

#include "ResistanceAttack.h"
#include "ResistanceBonusBridge.h"
#include "ResistanceMagicBridge.h"
#include "ResistanceMath.h"
#include "ResistanceValue.h"
#include "../../bonuses/Bonus.h"
#include "../../bonuses/BonusList.h"
#include "../../bonuses/BonusSelector.h"
#include "../../bonuses/IBonusBearer.h"
#include "../../json/JsonNode.h"
#include "../../spells/IncomingMagicalDamage.h"
#include "../../spells/ItemSpellRules.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
int64_t magicHitPenetration(const Rules & rules, const MagicHit & hit)
{
	if(hit.target && ignoresPenetration(*hit.target))
		return 0;
	// Nothing to ask when neither the dealer nor the hit can pierce.
	const bool dealerPierces = hit.dealer && hit.dealer->mayHaveBonusType(BonusType::RESISTANCE_PENETRATION);
	const int64_t ofTheHit = hit.penetrationOfTheHitBasisPoints
		+ (hit.dealer && hit.origin == MagicOrigin::HERO_SPELL ? itemSpellRules::firstSpellPenetration(*hit.dealer) : 0);
	if(!dealerPierces && ofTheHit <= 0)
		return 0;
	return penetrationBasisPointsOf(dealerPierces ? hit.dealer : nullptr, Kind::MAGIC, rules, ofTheHit);
}

std::string magicHitElementName(SpellDamageElement element)
{
	switch(element)
	{
		case SpellDamageElement::AIR: return "Air";
		case SpellDamageElement::FIRE: return "Fire";
		case SpellDamageElement::WATER: return "Water";
		case SpellDamageElement::EARTH: return "Earth";
		default: return "";
	}
}

/// The target's protection against the element of the hit, limited to the cap.
int32_t elementProtectionOf(const MagicHit & hit)
{
	return hit.target ? effectiveBasisPoints(spells::elementProtectionBasisPoints(*hit.target, hit.element)) : 0;
}

/// What remains after the spell's own penetration, which no cap limits.
int32_t afterSpellPenetration(const MagicHit & hit, int32_t used)
{
	if(hit.spellPenetrationBasisPoints <= 0 || (hit.target && ignoresPenetration(*hit.target)))
		return used;
	return static_cast<int32_t>(std::max<int64_t>(0, used - hit.spellPenetrationBasisPoints));
}

int64_t magicHitRaw(const MagicHit & hit)
{
	if(!hit.target)
		return hit.situationalBasisPoints;
	int64_t raw = hit.situationalBasisPoints + magicBridgedBasisPoints(*hit.target);
	if(hit.target->mayHaveBonusType(BonusType::RESISTANCE))
		raw += rawBasisPointsOf(*hit.target, Kind::MAGIC);
	return hit.keptPercent == 100 || raw <= 0 ? raw : raw * hit.keptPercent / 100;
}
}

bool groundsMagicHit(const MagicHit & hit)
{
	if(hit.passesGrounding || hit.origin != MagicOrigin::HERO_SPELL || hit.spellLevel <= 0 || !hit.target
		|| !hit.target->mayHaveBonusType(BonusType::SPELL_GROUNDING))
		return false;
	// Several sources do not add up: the highest grounded level applies.
	static const CSelector grounding = Selector::type()(BonusType::SPELL_GROUNDING);
	static const std::string key = "resistance_magic_spell_grounding";
	int32_t level = 0;
	const auto sources = hit.target->getBonuses(grounding, key);
	for(const auto & bonus : *sources)
		level = std::max(level, bonus->val);
	return hit.spellLevel <= level;
}

bool piercesAnImmunity(const MagicHit & hit)
{
	if(!hit.piercesImmunities || !hit.target)
		return false;
	if(hit.element != SpellDamageElement::NONE && spells::incomingElementPercent(*hit.target, hit.element) <= -100)
		return true;
	if(hit.spellLevel > 0 && hit.target->mayHaveBonusType(BonusType::LEVEL_SPELL_IMMUNITY))
	{
		const auto levels = hit.target->getBonusesOfType(BonusType::LEVEL_SPELL_IMMUNITY);
		if(!levels->empty() && levels->totalValue() >= hit.spellLevel)
			return true;
	}
	auto unpierced = hit;
	unpierced.passesGrounding = false;
	return groundsMagicHit(unpierced);
}

namespace
{
/// Of the resistances that apply to the hit only the highest counts: the
/// Magic Resistance (its sources add up under the cap), the protection
/// against the element, and the cap for a pierced immunity. A hit that
/// bypasses Resistance meets only the element protection.
int32_t highestForMagicHit(const MagicHit & hit)
{
	const int32_t element = elementProtectionOf(hit);
	if(hit.bypassesResistance)
		return element;
	// A pierced immunity falls to the highest Magic Resistance, not to nothing.
	if(piercesAnImmunity(hit))
		return EFFECTIVE_CAP_BASIS_POINTS;
	return std::max(element, effectiveBasisPoints(magicHitRaw(hit)));
}
}

int32_t usedForMagicHit(const Rules & rules, const MagicHit & hit)
{
	const int32_t highest = highestForMagicHit(hit);
	if(highest <= 0)
		return 0;
	return afterSpellPenetration(hit, usedBasisPoints(highest, hit.bypassesResistance ? 0 : magicHitPenetration(rules, hit)));
}

std::optional<int32_t> usedForMagicHit(const JsonNode & magicRules, const MagicHit & hit)
{
	if(!rulesActive(magicRules))
		return std::nullopt;
	return usedForMagicHit(Rules::fromCapturedRules(magicRules), hit);
}

std::optional<Breakdown> forMagicHit(const JsonNode & magicRules, const MagicHit & hit)
{
	if(!rulesActive(magicRules))
		return std::nullopt;
	std::vector<Source> sources;
	if(hit.target)
	{
		sources = collect(*hit.target, Kind::MAGIC);
		appendMagicBridgedSources(*hit.target, sources);
	}
	if(hit.situationalBasisPoints != 0)
	{
		Source battlefield;
		battlefield.basisPoints = static_cast<int32_t>(std::clamp<int64_t>(hit.situationalBasisPoints, std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()));
		battlefield.situational = true;
		sources.push_back(std::move(battlefield));
	}
	auto breakdown = resolve(Kind::MAGIC, std::move(sources), hit.bypassesResistance ? 0 : magicHitPenetration(Rules::fromCapturedRules(magicRules), hit));
	// When the element protection or a pierced immunity is the highest, it
	// replaces the Magic Resistance for this hit; it is named as its source.
	const int32_t highest = highestForMagicHit(hit);
	if(highest != breakdown.effectiveBasisPoints)
	{
		if(highest > 0)
		{
			Source replaced;
			replaced.basisPoints = highest;
			replaced.label = piercesAnImmunity(hit) && !hit.bypassesResistance ? std::string("Pierced immunity")
				: hit.keptPercent != 100 && highest != elementProtectionOf(hit) ? std::string("Reduced in this battle")
				: magicHitElementName(hit.element) + " protection";
			replaced.situational = true;
			breakdown.sources.push_back(std::move(replaced));
		}
		breakdown.effectiveBasisPoints = highest;
	}
	breakdown.usedBasisPoints = highest > 0
		? afterSpellPenetration(hit, usedBasisPoints(highest, breakdown.penetrationBasisPoints)) : 0;
	breakdown.penetrationBasisPoints = breakdown.effectiveBasisPoints - breakdown.usedBasisPoints;
	return breakdown;
}

bool countsElementProtection(const MagicHitRecord & record, SpellDamageElement element)
{
	return record.usedBasisPoints >= 0 && element != SpellDamageElement::NONE && record.hit.element == element;
}

std::optional<MagicHitRecord> resolveMagicHit(const JsonNode & magicRules, const MagicHit & hit)
{
	const auto used = usedForMagicHit(magicRules, hit);
	if(!used)
		return std::nullopt;
	MagicHitRecord record;
	record.hit = hit;
	record.usedBasisPoints = *used;
	record.grounded = groundsMagicHit(hit);
	return record;
}

int64_t applyResolvedMagicHit(MagicHitRecord & record, int64_t damage)
{
	if(record.usedBasisPoints < 0)
		return damage;
	const int64_t remaining = record.grounded ? 0 : applyToDamage(damage, record.usedBasisPoints);
	record.prevented += std::max<int64_t>(0, damage - remaining);
	return remaining;
}

int64_t applyMagicHit(const JsonNode & magicRules, MagicHitRecord & record, int64_t damage)
{
	auto resolved = resolveMagicHit(magicRules, record.hit);
	if(!resolved)
		return damage;
	record = *resolved;
	return applyResolvedMagicHit(record, damage);
}
}

VCMI_LIB_NAMESPACE_END
