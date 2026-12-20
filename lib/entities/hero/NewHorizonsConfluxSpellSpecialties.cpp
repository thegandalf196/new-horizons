/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsConfluxSpellSpecialties.h"
#include "NewHorizonsConfluxSpecialties.h"
#include "../../mapObjects/CGHeroInstance.h"
namespace newHorizonsHeroes
{
int wallOfFlameExtraRounds(const CGHeroInstance * hero)
{
	const auto * rules = confluxRules(hero, "core:luna");
	return rules && rules->wallOfFlame ? rules->wallOfFlame->extraRounds : 0;
}
int confluxSpellPotencyPercent(const CGHeroInstance * hero, SpellID spell)
{
	if(spell == SpellID::FIRE_WALL)
	{
		const auto * rules = confluxRules(hero, "core:luna");
		return rules && rules->wallOfFlame ? std::min(rules->wallOfFlame->maximumDamagePercent,
			static_cast<int>(hero->level) * rules->wallOfFlame->damagePercentPerLevel) : 0;
	}
	if(spell == SpellID::EARTHQUAKE || spell == SpellID::QUICKSAND)
	{
		const auto * rules = confluxRules(hero, "core:labetha");
		return rules && rules->earthsinger ? std::min(rules->earthsinger->maximumPotencyPercent,
			static_cast<int>(hero->level) * rules->earthsinger->potencyPercentPerLevel) : 0;
	}
	return 0;
}
int earthsingerQuicksandHoldRounds(const CGHeroInstance * hero)
{
	const auto * rules = confluxRules(hero, "core:labetha");
	if(!rules || !rules->earthsinger) return 0;
	const auto & row = *rules->earthsinger;
	return std::min(row.maximumQuicksandHoldRounds, row.quicksandHoldRounds
		+ static_cast<int>(hero->level) / row.levelsPerAdditionalHoldRound);
}
}
