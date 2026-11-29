/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../bonuses/BonusEnum.h"
#include <memory>
#include <string>

struct Bonus;
class BonusParameters;
class JsonNode;

namespace JsonBonusFortressParameters
{
/// Returns null for other stacking domains; reserved scaled Venom requires its scalar ramp.
std::shared_ptr<const BonusParameters> parse(BonusType type, const std::string & stacking, const JsonNode & value);
/// Preserves scalar ramp metadata from native integer and authored JsonNode parameter storage.
JsonNode toJson(const Bonus & bonus);
}
