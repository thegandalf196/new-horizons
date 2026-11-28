/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGHeroInstance.h"
#include "../entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../entities/hero/NewHorizonsConfluxSpecialties.h"

void CGHeroInstance::validateBattleTestedProgression(int32_t total, bool supported) const
{
	if(total == 0)
		return;
	if(!supported || total < 0)
		throw std::runtime_error("Invalid or unsupported Battle-Tested permanent progression");
	const auto * rules = newHorizonsHeroes::confluxRules(this, "core:brissa");
	if(!rules || !rules->battleTested)
		throw std::runtime_error("Battle-Tested progression requires its own captured specialty");
	const auto maximum = int64_t{rules->battleTested->maximumSpellPowerPerLevel} * std::max(1, static_cast<int>(level));
	if(total > maximum)
		throw std::runtime_error("Battle-Tested progression exceeds its captured level cap");
}

void CGHeroInstance::applyBattleTestedSpellPower(int32_t total)
{
	validateBattleTestedProgression(battleTestedSpellPower, true);
	validateBattleTestedProgression(total, true);
	if(total == battleTestedSpellPower)
		return;
	const auto expected = newHorizonsHeroes::battleTestedAward(*this);
	if(total < battleTestedSpellPower || expected <= 0 || int64_t{total} != int64_t{battleTestedSpellPower} + expected)
		throw std::runtime_error("Invalid Battle-Tested permanent Spell Power award");
	setPrimarySkill(PrimarySkill::SPELL_POWER, expected, ChangeValueMode::RELATIVE);
	battleTestedSpellPower = total;
}
