/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGHeroInstance.h"
#include "../entities/hero/NewHorizonsConfluxAdventureSpecialties.h"

void CGHeroInstance::applyBattleTestedSpellPower(int32_t total)
{
	if(total == battleTestedSpellPower)
		return;
	const auto expected = newHorizonsHeroes::battleTestedAward(*this);
	if(total < battleTestedSpellPower || expected <= 0 || int64_t{total} != int64_t{battleTestedSpellPower} + expected)
		throw std::runtime_error("Invalid Battle-Tested permanent Spell Power award");
	setPrimarySkill(PrimarySkill::SPELL_POWER, expected, ChangeValueMode::RELATIVE);
	battleTestedSpellPower = total;
}
