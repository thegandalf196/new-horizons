/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsStrongholdCombatSpecialties.h"
#include "StrongholdArmyCasualties.h"
#include "BattleAttackInfo.h"
#include "BattleInfo.h"
#include "Unit.h"
#include "../entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusParameters.h"
#include <cmath>
#include <limits>
namespace newHorizonsStrongholdCombat
{
namespace
{
constexpr auto identity = "new-horizons:dessa:vendetta:";
std::string sideIdentity(BattleSide side) { return std::string(identity) + std::to_string(static_cast<int>(side)); }
bool belongsTo(const Bonus & bonus, BattleSide side)
{
	return bonus.source == BonusSource::HERO_SPECIAL && bonus.type == BonusType::NONE
		&& bonus.sid == BonusSourceID(HeroTypeID(HeroTypeID::decode("core:dessa")))
		&& bonus.stacking == sideIdentity(side) && bonus.duration == BonusDuration::ONE_BATTLE && bonus.val > 0 && bonus.val <= 100;
}
}
std::vector<std::pair<uint32_t, Bonus>> vendettaMarks(const CBattleInfoCallback & callback,
	std::span<const ArmyCasualtyReceipt> casualties)
{
	std::vector<std::pair<uint32_t, Bonus>> result;
	for(const auto & casualty : casualties)
	{
		if((casualty.sourceSide != BattleSide::ATTACKER && casualty.sourceSide != BattleSide::DEFENDER)
			|| (casualty.targetSide != BattleSide::ATTACKER && casualty.targetSide != BattleSide::DEFENDER))
			continue;
		const auto * hero = callback.battleGetFightingHero(casualty.targetSide);
		const auto * rows = newHorizonsHeroes::strongholdRules(hero, "core:dessa");
		const auto * killer = callback.battleGetUnitByID(casualty.sourceUnit);
		if(casualty.killedAmount <= 0 || casualty.sourceSide == casualty.targetSide
			|| !rows || !rows->vendetta || !killer || !killer->alive() || killer->isGhost())
			continue;
		Bonus bonus(BonusDuration::ONE_BATTLE, BonusType::NONE, BonusSource::HERO_SPECIAL,
			rows->vendetta->at(hero->level), BonusSourceID(hero->getHeroTypeID()), BonusSubtypeID(), BonusValueType::BASE_NUMBER);
		bonus.stacking = sideIdentity(casualty.targetSide);
		bonus.statusIdentity = "vendetta";
		bonus.statusTags = {BonusStatusTag::DEBUFF, BonusStatusTag::NON_TRANSFERABLE};
		bonus.description.appendRawString("Vendetta: Dessa's army deals " + std::to_string(bonus.val) + "% more damage to this stack.");
		result.emplace_back(casualty.sourceUnit, std::move(bonus));
	}
	return result;
}
void applyVendettaCasualties(BattleInfo & battle, std::span<const ArmyCasualtyReceipt> casualties)
{
	for(const auto & [id, bonus] : vendettaMarks(battle, casualties))
	{
		const auto * unit = battle.battleGetUnitByID(id);
		std::vector<Bonus> previous;
		const auto marks = unit->getBonusesOfType(BonusType::NONE);
		for(const auto & old : *marks)
			if(old->stacking == bonus.stacking) previous.push_back(*old);
		battle.removeUnitBonus(id, previous);
		battle.addUnitBonus(id, {bonus});
	}
}
double vendettaMultiplier(const CBattleInfoCallback & callback, const BattleAttackInfo & attack)
{
	if(!attack.attacker || !attack.defender
		|| !attack.defender->hasBonusOfType(BonusType::NONE)) return 1.0;
	const auto side = callback.playerToSide(callback.battleGetOwner(attack.attacker));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) return 1.0;
	const auto * rows = newHorizonsHeroes::strongholdRules(callback.battleGetFightingHero(side), "core:dessa");
	if(!rows || !rows->vendetta) return 1.0;
	int percent = 0;
	const auto marks = attack.defender->getBonusesOfType(BonusType::NONE);
	for(const auto & bonus : *marks)
		if(belongsTo(*bonus, side)) percent = std::max(percent, bonus->val);
	return 1.0 + static_cast<double>(percent) / 100;
}
int64_t vendettaDamage(const CBattleInfoCallback & callback, const battle::Unit & source,
	const battle::Unit & target, int64_t amount)
{
	if(amount <= 0) return amount;
	const BattleAttackInfo attack(&source, &target, 0, false);
	const auto multiplier = vendettaMultiplier(callback, attack);
	const auto percent = static_cast<int64_t>(std::lround((multiplier - 1) * 100));
	if(percent <= 0) return amount;
	const auto maximum = std::numeric_limits<int64_t>::max();
	const auto whole = amount / 100;
	const auto remainder = amount % 100 * percent / 100;
	if(whole > maximum / percent || whole * percent > maximum - remainder) return maximum;
	const auto extra = whole * percent + remainder;
	return amount > maximum - extra ? maximum : amount + extra;
}

}
