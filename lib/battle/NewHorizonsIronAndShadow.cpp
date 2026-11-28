/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsIronAndShadow.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "BattleAttackInfo.h"
#include "Unit.h"
#include "../bonuses/BonusList.h"
#include "../entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/SetStackEffect.h"
#include "../spells/ISpellMechanics.h"
#include "../spells/CSpell.h"
namespace newHorizonsIronAndShadow
{
namespace
{
constexpr auto IRON_SHADOW = "new-horizons:dungeon-specialty:iron-and-shadow";
}
void markRecipients(ServerCallback & server, const CBattleInfoCallback & battle,
	const spells::Mechanics & mechanics, const std::vector<uint32_t> & recipients)
{
	const auto * hero = mechanics.getHeroCaster();
	const int percent = newHorizonsHeroes::ironAndShadowDamagePercent(hero);
	const auto * state = battle.getBattle();
	const auto side = mechanics.getEffectCasterSide();
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || percent <= 0 || !hero || !state || !mechanics.isGenuineHeroCast()
		|| mechanics.isRunicReflectionShare()
		|| state->getSideHero(mechanics.getEffectCasterSide()) != hero)
		return;
	const auto & schools = state->getMagicRules()["spells"][mechanics.getSpell()->getJsonKey()]["schools"].Vector();
	if(std::ranges::none_of(schools, [](const auto & school) { return school.String() == "new-horizons:shadow"; }))
		return;
	SetStackEffect packet;
	packet.battleID = state->getBattleID();
	for(const auto id : recipients)
	{
		const auto * unit = battle.battleGetUnitByID(id);
		if(!unit || !unit->alive() || unit->isGhost() || battle.battleGetOwner(unit) == hero->getOwner()) continue;
		Bonus mark(BonusDuration::N_TURNS, BonusType::NONE, BonusSource::HERO_SPECIAL, percent, BonusSourceID(hero->getHeroTypeID()));
		mark.stacking = IRON_SHADOW;
		mark.turnsRemain = 1;
		mark.spellCasterOwner = hero->getOwner();
		mark.description.appendRawString("Iron and Shadow");
		std::vector<Bonus> previous;
		const auto bonuses = unit->getBonusesOfType(BonusType::NONE);
		for(const auto & bonus : *bonuses)
			if(bonus->stacking == IRON_SHADOW) previous.push_back(*bonus);
		if(!previous.empty()) packet.toRemove.emplace_back(id, std::move(previous));
		packet.toAdd.emplace_back(id, std::vector<Bonus>{mark});
	}
	if(!packet.toAdd.empty()) server.apply(packet);
}
double attackDamageMultiplier(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	if(!attack.physicalDamage || !attack.attacker || !attack.defender
		|| !attack.defender->mayHaveBonusType(BonusType::NONE)) return 1.0;
	const auto owner = battle.battleGetOwner(attack.attacker);
	int percent = 0;
	const auto bonuses = attack.defender->getBonusesOfType(BonusType::NONE);
	for(const auto & bonus : *bonuses)
		if(bonus->stacking == IRON_SHADOW && bonus->spellCasterOwner == owner)
			percent = std::max(percent, bonus->val);
	return 1.0 + percent / 100.0;
}
}
