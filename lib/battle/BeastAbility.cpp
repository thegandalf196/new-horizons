/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BeastAbility.h"
#include "../bonuses/IBonusBearer.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace beastAbility
{
namespace
{
constexpr int32_t UNLOCKED = 100;
}

const std::array<const char *, static_cast<size_t>(Ability::COUNT)> & identifiers()
{
	static constexpr std::array<const char *, static_cast<size_t>(Ability::COUNT)> names{
		"cannibalism", "caudalAutotomy", "parasitism", "livingStone", "deathIncarnate", "oviposition",
		"immortalFlesh", "patientStalkers", "leechingParasites", "naturalVenom", "domestication",
		"survivalOfTheFittest", "hazardousBeastsRank", "cannibalismFeast",
		"ovipositionClutch", "ovipositionHatched", "ovipositionBrood", "parasitismInfestation", "parasitismLeech",
		"parasitismPool", "parasitismBrood"};
	return names;
}

BonusSubtypeID subtypeFor(Ability ability)
{
	// The identifiers of the same name are registered with these numbers.
	return BonusCustomSubtype(static_cast<int32_t>(ability));
}

int32_t potency(const IBonusBearer & bearer, Ability ability)
{
	if(!bearer.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return 0;
	const int32_t value = bearer.valOfBonuses(BonusType::BEAST_ABILITY, subtypeFor(ability));
	return value >= UNLOCKED ? value : 0;
}

bool has(const IBonusBearer & bearer, Ability ability)
{
	return potency(bearer, ability) > 0;
}

int64_t scaled(const IBonusBearer & bearer, Ability ability, int64_t base)
{
	return base * potency(bearer, ability) / UNLOCKED;
}
}

VCMI_LIB_NAMESPACE_END
