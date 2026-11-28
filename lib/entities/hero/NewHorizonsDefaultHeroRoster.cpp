/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsDefaultHeroRoster.h"
#include "NewHorizonsRuleValidation.h"
#include "NewHorizonsHeroRules.h"
#include "CHero.h"

namespace newHorizonsHeroes
{
void validateDefaultHeroRosterReplacements(const JsonNode & revised)
{
	if(!revised.isStruct() || !revised.Struct().contains("defaultHeroRosterReplacements")) return;
	const auto & row = revised["defaultHeroRosterReplacements"];
	detail::fields(row, {"core:septienna"});
	detail::require(row.Struct().size() == 1 && row["core:septienna"].isString()
		&& row["core:septienna"].String() == "new-horizons:vulnavia", "authored fresh Necropolis replacement");
	const HeroTypeID oldHero(detail::resolve(HeroTypeID::entityType(), "core:septienna"));
	const HeroTypeID newHero(detail::resolve(HeroTypeID::entityType(), row["core:septienna"].String()));
	detail::require(oldHero != newHero && oldHero.toHeroType() && newHero.toHeroType()
		&& !oldHero.toHeroType()->special && !newHero.toHeroType()->special, "ordinary replacement identities");
}

void applyDefaultHeroRosterReplacements(std::set<HeroTypeID> & defaults, const JsonNode & development)
{
	if(!usesRules(development)) return;
	const auto & revised = development["revisedSpecialties"];
	validateDefaultHeroRosterReplacements(revised);
	if(!revised.isStruct() || !revised.Struct().contains("defaultHeroRosterReplacements")) return;
	for(const auto & [oldKey, newKey] : revised["defaultHeroRosterReplacements"].Struct())
	{
		const HeroTypeID oldHero(detail::resolve(HeroTypeID::entityType(), oldKey));
		if(defaults.erase(oldHero))
			defaults.insert(HeroTypeID(detail::resolve(HeroTypeID::entityType(), newKey.String())));
	}
}
}
