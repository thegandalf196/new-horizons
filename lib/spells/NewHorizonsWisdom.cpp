/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsWisdom.h"
#include "NewHorizonsMagic.h"
#include "CSpell.h"
#include "HeroSpellCastContext.h"
#include "SpellCostDiscount.h"
#include "../battle/IBattleState.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusParameters.h"
#include "../bonuses/BonusSelector.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"
#include "../ResourceSet.h"
#include <algorithm>
namespace newHorizonsWisdom
{
namespace
{
constexpr int64_t MANA_CONSERVATION_MAXIMUM = 10;

int32_t streakPercent(const CGHeroInstance & hero, const WisdomCombatState & state)
{
	const auto streak = hero.getFirstBonus(Selector::type()(BonusType::SPELL_STREAK_EFFECTIVENESS));
	if(!streak || !streak->parameters || streak->val <= 0)
		return 0;
	const auto most = static_cast<uint64_t>(std::max(0, streak->parameters->toNumber()));
	return static_cast<int32_t>(std::min(most, std::min<uint64_t>(state.castsTogether(), most) * streak->val));
}
}

int32_t familiarityCost(int32_t ordinary, uint32_t prior)
{
	if(ordinary <= 0)
		return ordinary;
	const int64_t percent = 100 - 5 * std::min<uint32_t>(20, prior);
	return spellCostDiscount::apply(ordinary, percent);
}
int32_t effectivenessBonusPercent(const CGHeroInstance * hero, const IBattleInfo & battle, BattleSide side, SpellID spell)
{
	if(!hero || !spell.hasValue() || battle.getSideHero(side) != hero || !newHorizonsMagic::rulesActive(battle.getMagicRules()))
		return 0;
	const auto & state = battle.getWisdomCombatState(side);
	int32_t bonus = 0;
	if(hero->hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.arcaneMomentum"))
		bonus += state.momentumBonusPercent(battle.getRound());
	if(hero->hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.arcaneInsight") && state.priorCasts(spell) == 0)
		bonus += 25;
	if(archmagePenetrationPercent(hero, battle.getMagicRules(), spell))
		bonus += 20;
	return bonus + streakPercent(*hero, state) + constantEffectivenessPercent(*hero, spell);
}
int32_t constantEffectivenessPercent(const CGHeroInstance & hero, SpellID spell)
{
	if(!spell.hasValue() || !hero.hasBonusOfType(BonusType::SPELL_EFFECTIVENESS))
		return 0;
	const auto kind = newHorizonsMagic::helpfulOrHarmful(*spell.toSpell());
	return kind ? std::max(0, hero.valOfBonuses(BonusType::SPELL_EFFECTIVENESS, *kind)) : 0;
}
int32_t archmagePenetrationPercent(const CGHeroInstance * hero, const JsonNode & rules, SpellID spell)
{
	const int level = spell.hasValue() ? newHorizonsMagic::spellLevel(rules, spell) : 0;
	return hero && newHorizonsMagic::rulesActive(rules) && (level == 4 || level == 5)
		&& hero->hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.archmage") ? 10 : 0;
}
ResourceSet adventureSpellPurchaseCost(const JsonNode & rules, SpellID spell, const CGTownInstance & town)
{
	auto result = newHorizonsMagic::adventureSpellUnlockCost(rules, spell);
	const auto * hero = town.getVisitingHero();
	if(hero && hero->getOwner() == town.getOwner()
		&& hero->hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.spellScholar"))
		for(auto & component : result)
			component = (component * 75 + 99) / 100;
	return result;
}
int32_t conservationRecovery(const CGHeroInstance & hero, int64_t spent)
{
	if(spent <= 0 || !newHorizonsMagic::spellPointRulesActive(hero.getMagicRules())
		|| !hero.hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.manaConservation"))
		return 0;
	return static_cast<int32_t>(std::min<int64_t>(std::min<int64_t>(MANA_CONSERVATION_MAXIMUM, spent / 5),
		std::max<int64_t>(0, static_cast<int64_t>(hero.manaLimit()) - hero.getNormalSpellPoints())));
}
int32_t fastingRecovery(const CGHeroInstance & hero, bool victorious, bool completedHeroCast)
{
	if(!victorious || completedHeroCast || !newHorizonsMagic::spellPointRulesActive(hero.getMagicRules())
		|| !hero.hasActivePerk("new-horizons:wisdom", "new-horizons:wisdom.manaFasting"))
		return 0;
	return static_cast<int32_t>(std::min<int64_t>(hero.manaLimit() / 10,
		std::max<int64_t>(0, static_cast<int64_t>(hero.manaLimit()) - hero.getNormalSpellPoints())));
}
}
