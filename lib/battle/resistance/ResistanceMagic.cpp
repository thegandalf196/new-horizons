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
	if(!dealerPierces && hit.penetrationOfTheHitBasisPoints <= 0)
		return 0;
	return penetrationBasisPointsOf(dealerPierces ? hit.dealer : nullptr, Kind::MAGIC, rules, hit.penetrationOfTheHitBasisPoints);
}

int64_t magicHitRaw(const MagicHit & hit)
{
	if(!hit.target)
		return hit.situationalBasisPoints;
	int64_t raw = hit.situationalBasisPoints + magicBridgedBasisPoints(*hit.target);
	if(hit.target->mayHaveBonusType(BonusType::RESISTANCE))
		raw += rawBasisPointsOf(*hit.target, Kind::MAGIC);
	return raw;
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

int32_t usedForMagicHit(const Rules & rules, const MagicHit & hit)
{
	if(hit.bypassesResistance)
		return 0;
	const int32_t effective = effectiveBasisPoints(magicHitRaw(hit));
	return effective > 0 ? usedBasisPoints(effective, magicHitPenetration(rules, hit)) : 0;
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
	if(hit.bypassesResistance)
	{
		breakdown.penetrationBasisPoints = breakdown.effectiveBasisPoints;
		breakdown.usedBasisPoints = 0;
	}
	return breakdown;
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
