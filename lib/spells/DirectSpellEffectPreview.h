/* DirectSpellEffectPreview.h, part of VCMI / New Horizons; GPL v2.0 or later. */
#pragma once
#include "SpellEffectPreview.h"
class JsonNode;
namespace newHorizonsMagic
{
std::optional<int64_t> directSpellRawPotential(const CGHeroInstance & hero, const CSpell & spell,
	const JsonNode & rules, int32_t power, int32_t directCoefficient, int32_t empower, int64_t * counted = nullptr);
SpellEffectPreview directSpellEffectPreview(const CGHeroInstance & hero, const CSpell & spell,
	const JsonNode & rules, int32_t power, int32_t directCoefficient,
	int32_t empower, int32_t numericalCoefficient,
	const PreviewDamageCoefficients & other, const CBattleInfoCallback * callback);
}
