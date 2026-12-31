/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "WitchHutSpells.h"
#include "../CBattleInfoCallback.h"
#include "../Unit.h"
#include "../BeastAbility.h"
#include "TentActionPlan.h"
#include "../../bonuses/BonusSelector.h"
#include "../../spells/AbilityCaster.h"
#include "../../spells/BonusCaster.h"
#include "../../spells/CSpell.h"
#include "../../spells/ISpellMechanics.h"
#include "../../GameLibrary.h"
#include "../../modding/IdentifierStorage.h"
#include "../../entities/hero/HeroAttributeScale.h"
#include "../../modding/ModScope.h"
#include <array>

namespace tentActions
{
std::vector<SpellID> witchHutSpellPool()
{
	static constexpr std::array<const char *, 3> identifiers{
		"new-horizons:regeneration", "new-horizons:hydrasVitality", "new-horizons:vampirism"};
	std::vector<SpellID> result;
	for(const auto * identifier : identifiers)
		if(const auto decoded = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "spell", identifier, true))
			result.emplace_back(*decoded);
	return result;
}

void configureWitchHutCast(spells::BattleCast & cast, int spellPower)
{
	cast.setSpellLevel(1);
	cast.setEffectPower(spellPower * heroAttributes::RATING_PER_POINT);
}

std::vector<SpellID> witchHutBuffs(const CBattleInfoCallback & battle,
	const battle::Unit & healer, const battle::Unit & patient, int spellPower)
{
	std::vector<SpellID> result;
	const spells::AbilityCaster caster(&healer, 1);
	for(const auto spell : witchHutSpellPool())
	{
		const auto * definition = spell.toSpell();
		if(!definition || patient.hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell))))
			continue;
		// Immortal Flesh already keeps the top creature whole: it counts as having Regeneration.
		if(definition->getJsonKey() == "new-horizons:regeneration"
			&& beastAbility::has(patient, beastAbility::Ability::IMMORTAL_FLESH))
			continue;
		spells::BattleCast cast(&battle, &caster, spells::Mode::PASSIVE, definition);
		configureWitchHutCast(cast, spellPower);
		const spells::Target target{spells::Destination(&patient)};
		if(cast.mechanicsForTarget(target)->canBeCastAt(target))
			result.push_back(spell);
	}
	return result;
}

bool heroItemOrWitchHutCast(const CBattleInfoCallback & battle, spells::Mode mode,
	const spells::Caster * caster, const CGHeroInstance * castingHero)
{
	if(mode == spells::Mode::HERO)
		return castingHero != nullptr;
	if(mode != spells::Mode::PASSIVE || !caster)
		return false;
	if(const auto * item = dynamic_cast<const spells::BonusCaster *>(caster); item && item->fromArtifact())
		return castingHero != nullptr || caster->getHeroCaster() != nullptr;
	const auto * unit = battle.battleGetUnitByID(caster->getCasterUnitId());
	const auto tent = unit && unit->isFirstAidTent() ? context(battle, unit) : std::nullopt;
	return tent && tent->kind == Kind::WITCH_HUT;
}
}
