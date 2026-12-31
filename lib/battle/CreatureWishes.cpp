/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CreatureWishes.h"

#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "NewHorizonsPuppetMaster.h"
#include "Unit.h"
#include "../CStack.h"
#include "../GameLibrary.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"
#include "../entities/hero/NewHorizonsGenieSage.h"
#include "../spells/CSpell.h"
#include "../spells/CSpellHandler.h"
#include "../spells/ISpellMechanics.h"
#include "../spells/NewHorizonsSpellAvailability.h"

namespace creatureWishes
{
namespace
{
/// The effects that leave a status on the chosen creature and do nothing else. The Chosen stays out:
/// an army has one Chosen creature, and a random wish must not take that from the hero.
bool leavesEnchantment(const CSpell & spell, int32_t effectLevel)
{
	const auto & level = spell.getLevelInfo(effectLevel);
	if(!spell.hasBattleEffects())
		return !level.effects.Struct().empty() || !level.cumulativeEffects.Struct().empty();
	return std::ranges::any_of(level.battleEffects.Struct(), [](const auto & entry)
	{
		const auto & type = entry.second["type"].String();
		return type == "timed" || type == "core:timed"
			|| type == "core:focusMagicEnchantment" || type == "core:vampirismEffect";
	});
}

/// Wishes that would do nothing for this creature in this battle.
bool pointless(const CBattleInfoCallback & battle, const battle::Unit & subject, const CSpell & spell)
{
	const auto anyEnemy = [&](const auto & predicate)
	{
		return !battle.battleGetStacksIf([&](const CStack * stack)
		{
			return stack->unitOwner() != subject.unitOwner() && stack->isValidTarget(false) && predicate(*stack);
		}).empty();
	};
	const auto noEnemyHero = [&] { return !battle.battleHasHero(battle.otherSide(subject.unitSide())); };

	switch(spell.getId().toEnum())
	{
	case SpellID::SHIELD:
	case SpellID::FIRE_SHIELD:
		return !anyEnemy([](const CStack & stack) { return !stack.canShoot(); });
	case SpellID::AIR_SHIELD:
		return !anyEnemy([](const CStack & stack) { return stack.canShoot(); });
	case SpellID::ANTI_MAGIC:
	case SpellID::MAGIC_MIRROR:
	case SpellID::PROTECTION_FROM_AIR:
	case SpellID::PROTECTION_FROM_EARTH:
	case SpellID::PROTECTION_FROM_FIRE:
	case SpellID::PROTECTION_FROM_WATER:
		return noEnemyHero();
	case SpellID::BLOODLUST:
		return subject.canShoot();
	case SpellID::PRECISION:
		return !subject.canShoot();
	case SpellID::SLAYER:
		return !anyEnemy([](const CStack & stack) { return stack.hasBonusOfType(BonusType::KING); });
	default:
		break;
	}

	const auto key = spell.getJsonKey();
	if(key == "new-horizons:focusMagic")
		return !subject.canShoot();
	if(key == "new-horizons:holyArmor")
		return noEnemyHero();
	return false;
}

int32_t castLevel(const battle::Unit & caster, const CSpell & spell)
{
	int32_t level = 0;
	if(const auto ability = caster.getBonus(Selector::type()(BonusType::RANDOM_SPELLCASTER)))
		vstd::amax(level, ability->val);
	if(const auto ability = caster.getBonus(Selector::typeSubtype(BonusType::SPELLCASTER, BonusSubtypeID(spell.getId()))))
		vstd::amax(level, ability->val);
	if(spell.getLevel() > 0)
		vstd::amax(level, caster.valOfBonuses(BonusType::MAGIC_SCHOOL_SKILL, BonusSubtypeID(SpellSchool::ANY)));
	return level;
}
}

bool inPool(const JsonNode & magicRules, const CSpell & spell, Kind kind, int32_t effectLevel)
{
	return spell.isCombat() && !spell.isDamage() && !spell.isOffensive()
		&& (kind == Kind::BLESSING ? spell.isPositive() : spell.isNegative())
		&& spell.getTargetType() == spells::AimType::CREATURE
		&& leavesEnchantment(spell, effectLevel)
		&& newHorizonsMagic::spellIsCurrent(magicRules, spell.getId());
}

std::vector<SpellID> available(const CBattleInfoCallback & battle, const battle::Unit & caster,
	const battle::Unit & subject, Kind kind)
{
	std::vector<SpellID> result;
	const auto & magicRules = battle.getBattle()->getMagicRules();
	newHorizonsPuppetMaster::ActionControllerCaster actionCaster(&caster, battle.battleGetActionController(&caster));
	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell)
			continue;
		const auto level = castLevel(caster, *spell);
		if(!inPool(magicRules, *spell, kind, level)
			|| subject.hasBonus(Selector::source(BonusSource::SPELL_EFFECT, BonusSourceID(spell->getId())))
			|| pointless(battle, subject, *spell))
			continue;
		spells::BattleCast cast(&battle, &actionCaster, spells::Mode::CREATURE_ACTIVE, spell.get());
		cast.setSpellLevel(level);
		const auto mechanics = spell->battleMechanics(&cast);
		if(!mechanics->isMassive() && mechanics->canBeCastAt({spells::Destination(&subject)}))
			result.push_back(spell->getId());
	}
	return result;
}

bool isDefaultClickCreatureSpell(const battle::Unit & caster, SpellID spell)
{
	return !caster.hasBonusOfType(BonusType::NO_SPELLCAST_BY_DEFAULT)
		&& !newHorizonsHeroes::isGenieLuckSpell(spell);
}
}
