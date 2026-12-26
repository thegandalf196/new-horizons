/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemOpenings.h"

#include "../CGameHandler.h"

#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/ItemDay.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/spells/BonusCaster.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsRegeneration.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"
#include "../../lib/spells/NewHorizonsSpellcraft.h"

namespace itemOpenings
{
namespace
{
constexpr int32_t EXPERT = 3;

void mark(CGameHandler & handler, const CGHeroInstance & hero, BonusType type, BonusDuration::Type duration, SpellID spell)
{
	GiveBonus pack(GiveBonus::ETarget::OBJECT, hero.id,
		Bonus(duration, type, BonusSource::OTHER, 0, BonusSourceID(spell), BonusSubtypeID(spell)));
	handler.giveHeroBonus(&pack);
}

void castOnArmy(CGameHandler & handler, const CBattleInfoCallback & battle, const CGHeroInstance & hero,
	const std::shared_ptr<const Bonus> & item, SpellID spell)
{
	const spells::BonusCaster caster(&hero, item);
	// These two spells take one living stack at a time and know no massive form.
	if(newHorizonsRegenerationEffects::isSpell(spell.toSpell(), hero.getMagicRules())
		|| spell.toSpell()->getJsonKey() == "new-horizons:hydrasVitality")
	{
		for(const auto * unit : battle.battleGetUnitsIf([&](const battle::Unit * candidate)
			{ return battle.battleMatchOwner(hero.getOwner(), candidate, true) && newHorizonsRegenerationEffects::eligible(candidate); }))
		{
			spells::BattleCast single(&battle, &caster, spells::Mode::PASSIVE, spell.toSpell());
			single.setSpellLevel(EXPERT);
			single.setExactEffectDuration(item->val);
			single.castIfPossible(handler.spellcastEnvironment(), spells::Target{spells::Destination(unit)});
		}
		return;
	}
	spells::BattleCast cast(&battle, &caster, spells::Mode::PASSIVE, spell.toSpell());
	cast.setSpellLevel(EXPERT);
	cast.setExactEffectDuration(item->val);
	cast.forceMassive = true;
	cast.castIfPossible(handler.spellcastEnvironment(), spells::Target());
}

bool canBeBorrowed(const CGHeroInstance & hero, const CGHeroInstance & enemy, const CSpell & spell, int32_t highestLevel)
{
	const int32_t level = hero.getSpellLevel(&spell);
	return spell.isCombat() && !spell.isSpecial() && !spell.isCreatureAbility() && level >= 1 && level <= highestLevel
		&& newHorizonsMagic::spellAllowedByHeroRoster(hero.getMagicRules(), spell.getId())
		&& enemy.canCastThisSpell(&spell) && !hero.canCastThisSpell(&spell);
}
}

void borrowEnemySpell(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero)
{
	const auto * enemy = battle.battleGetFightingHero(battle.otherSide(side));
	const int32_t highestLevel = hero.valOfBonuses(BonusType::MIRRORED_SPELL);
	if(!enemy || highestLevel <= 0)
		return;
	const CSpell * best = nullptr;
	for(const auto & spell : LIBRARY->spellh->objects)
		if(spell && canBeBorrowed(hero, *enemy, *spell, highestLevel)
			&& (!best || hero.getSpellLevel(spell.get()) > hero.getSpellLevel(best)))
			best = spell.get();
	if(!best)
		return;
	mark(handler, hero, BonusType::BORROWED_SPELL, BonusDuration::ONE_BATTLE, best->getId());
	BattleLogMessage message;
	message.battleID = battle.getBattle()->getBattleID();
	MetaString line;
	line.appendTextID("new-horizons.artifact.borrowedSpell");
	line.replaceTextID(hero.getNameTextID());
	line.replaceName(best->getId());
	message.lines.push_back(std::move(line));
	handler.sendAndApply(message);
}

void castWaitingSpells(CGameHandler & handler, const CBattleInfoCallback & battle, const CGHeroInstance & hero)
{
	static const CSelector spentThisWeek = Selector::type()(BonusType::WEEKLY_OPENING_SPELL).And(Selector::sourceTypeSel(BonusSource::OTHER));
	if(newHorizonsItemDay::mapEffect(hero, BonusType::WEEKLY_OPENING_SPELL) > 0 && !hero.hasBonus(spentThisWeek))
	{
		const auto weekly = hero.getFirstBonus(Selector::type()(BonusType::WEEKLY_OPENING_SPELL));
		const auto spell = weekly->subtype.as<SpellID>();
		mark(handler, hero, BonusType::WEEKLY_OPENING_SPELL, BonusDuration::ONE_WEEK, spell);
		castOnArmy(handler, battle, hero, weekly, spell);
	}
	const auto keeper = hero.getFirstBonus(Selector::type()(BonusType::KEEPS_LAST_SPELL));
	const auto kept = hero.getFirstBonus(Selector::type()(BonusType::KEPT_SPELL));
	if(!kept)
		return;
	const auto spell = kept->subtype.as<SpellID>();
	RemoveBonus used(GiveBonus::ETarget::OBJECT);
	used.whoID = hero.id;
	used.source = BonusSource::OTHER;
	used.id = BonusSourceID(spell);
	handler.sendAndApply(used);
	if(keeper)
		castOnArmy(handler, battle, hero, keeper, spell);
}

void fireCatapult(CGameHandler & handler, const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero)
{
	if(side != BattleSide::ATTACKER || !hero.hasBonusOfType(BonusType::OPENING_CATAPULT) || battle.getAttackableWallParts().empty())
		return;
	const auto machines = battle.battleGetStacksIf([side](const CStack * stack)
	{
		return stack->unitSide() == side && stack->alive() && stack->isCatapult();
	});
	if(machines.empty())
		return;
	const auto * catapult = machines.front();
	const auto ability = catapult->getFirstBonus(Selector::type()(BonusType::CATAPULT));
	if(!ability || ability->subtype == BonusSubtypeID())
		return;
	spells::BattleCast shot(&battle, catapult, spells::Mode::SPELL_LIKE_ATTACK, ability->subtype.as<SpellID>().toSpell());
	shot.setSpellLevel(catapult->valOfBonuses(Selector::typeSubtype(BonusType::CATAPULT_EXTRA_SHOTS, ability->subtype)));
	shot.cast(handler.spellcastEnvironment(), battle::Target());
}

void keepLastSpell(CGameHandler & handler, const CGHeroInstance & winner, const std::vector<SpellID> & cast)
{
	if(!winner.hasBonusOfType(BonusType::KEEPS_LAST_SPELL) || winner.hasBonusOfType(BonusType::KEPT_SPELL))
		return;
	const auto kept = std::find_if(cast.rbegin(), cast.rend(), [&winner](const SpellID & id)
	{
		const auto * spell = id.toSpell();
		return spell && spell->isPositive() && spell->getJsonKey() != "new-horizons:theChosen"
			&& newHorizonsSpellcraft::roundTemporary(*spell, std::clamp(winner.getEffectLevel(spell), 0, 3));
	});
	if(kept == cast.rend())
		return;
	mark(handler, winner, BonusType::KEPT_SPELL, BonusDuration::PERMANENT, *kept);
	InfoWindow notice;
	notice.player = winner.getOwner();
	notice.text.appendTextID("new-horizons.artifact.keptSpell");
	notice.text.replaceName(*kept);
	notice.components.emplace_back(ComponentType::SPELL, *kept);
	handler.showInfoDialog(&notice);
}
}
