/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HomelandRegalia.h"

#include "../../battle/resistance/ResistanceCollect.h"
#include "../../bonuses/BonusSelector.h"
#include "../../mapObjects/CGHeroInstance.h"

namespace homelandRegalia
{
bool worn(const IBonusBearer & bearer)
{
	return bearer.mayHaveBonusType(BonusType::HOMELAND_REGALIA) && bearer.valOfBonuses(BonusType::HOMELAND_REGALIA) > 0;
}

bool worn(const CGHeroInstance * hero)
{
	return hero && worn(static_cast<const IBonusBearer &>(*hero));
}

std::string skillOfTown(const CGHeroInstance & hero)
{
	static constexpr std::array skills{"divineMandate", "sylvanLuck", "metamagic", "shroudOfMalassa", "demonicGating",
		"necromancy", "bloodrage", "bulwarkOfTheMire", "elementalRebirth"};
	const auto found = std::ranges::find_if(hero.secSkills, [](const auto & entry)
	{
		return entry.second > 0 && std::ranges::any_of(skills, [&entry](const char * skill)
		{
			return entry.first.hasValue() && SecondarySkill::encode(entry.first.getNum()) == std::string("new-horizons:") + skill;
		});
	});
	return found == hero.secSkills.end() ? std::string() : SecondarySkill::encode(found->first.getNum());
}

std::string effectTextID(const CGHeroInstance & hero)
{
	const auto skill = skillOfTown(hero);
	return skill.empty() ? skill : "new-horizons.homelandRegalia." + skill.substr(skill.find(':') + 1);
}

bool firstPrayerWaits(const CGHeroInstance & hero)
{
	static const CSelector spent = Selector::type()(BonusType::HOMELAND_REGALIA).And(Selector::sourceTypeSel(BonusSource::OTHER));
	return worn(&hero) && !hero.hasBonus(spent);
}

Bonus firstPrayerSpent()
{
	return Bonus(BonusDuration::ONE_BATTLE, BonusType::HOMELAND_REGALIA, BonusSource::OTHER, 0, BonusSourceID());
}

std::vector<Bonus> flankingResistance()
{
	std::vector<Bonus> result;
	for(const auto & subtype : {resistance::subtypeFor(resistance::Kind::MELEE), resistance::subtypeFor(resistance::Kind::RANGED)})
	{
		Bonus guard(BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION, BonusType::RESISTANCE, BonusSource::OTHER,
			FLANKING_RESISTANCE, BonusSourceID(), subtype);
		// A second flanking attack before that turn adds nothing.
		guard.stacking = "homelandRegalia";
		guard.description.appendTextID("new-horizons.artifact.flankingResistance");
		result.push_back(std::move(guard));
	}
	return result;
}
}
