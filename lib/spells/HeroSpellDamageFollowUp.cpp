/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroSpellDamageFollowUp.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../combatScripts/nativeEvents/NativeEventCommon.h"
#include "../json/JsonNode.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/PacksForClientBattle.h"
#include "../texts/MetaString.h"
#include <vcmi/ServerCallback.h>

namespace heroSpellDamage
{
const battle::Unit * mostWoundedUndead(const CBattleInfoCallback & battle, BattleSide side, int64_t & missing)
{
	const battle::Unit * result = nullptr;
	missing = 0;
	for(const auto * unit : battle.battleGetAllUnits(false))
	{
		if(unit->unitSide() != side || !unit->alive() || unit->isGhost() || unit->isClone() || !unit->hasBonusOfType(BonusType::UNDEAD))
			continue;
		const auto lost = int64_t{unit->unitBaseAmount()} * unit->getMaxHealth() - unit->getAvailableHealth();
		if(lost <= missing)
			continue;
		missing = lost;
		result = unit;
	}
	return result;
}

namespace
{
void mendUndead(const nativeEvents::Context & context, BattleSide side, int64_t health)
{
	int64_t missing = 0;
	const auto * unit = health > 0 ? mostWoundedUndead(context.battle, side, missing) : nullptr;
	if(!unit)
		return;
	const auto [healed, raised] = nativeEvents::heal(context, *unit, std::min(health, missing), EHealLevel::RESURRECT, EHealPower::PERMANENT);
	if(healed <= 0 || !context.server.describeChanges())
		return;
	BattleLogMessage message;
	message.battleID = context.battle.getBattle()->getBattleID();
	MetaString line;
	line.appendTextID(raised > 0 ? "new-horizons.championClass.gravecaller.raising" : "new-horizons.championClass.gravecaller.mending");
	line.replaceName(unit->creatureId(), unit->getCount());
	line.replaceNumber(healed);
	if(raised > 0)
		line.replaceNumber(raised);
	message.lines.push_back(std::move(line));
	context.server.apply(message);
}

/// One mark holds until the round ends; a second hit in the same round adds nothing.
void openWounds(const nativeEvents::Context & context, PlayerColor owner, int percent, std::span<const BattleStackAttacked> injuries)
{
	for(const auto & injury : injuries)
	{
		const auto * unit = context.battle.battleGetUnitByID(injury.stackAttacked);
		if(injury.damageAmount <= 0 || percent <= 0 || !unit || !unit->alive() || unit->isGhost()
			|| context.battle.battleGetOwner(unit) == owner || unit->hasBonusOfType(BonusType::SPELL_WOUND))
			continue;
		Bonus wound(BonusDuration::N_TURNS, BonusType::SPELL_WOUND, BonusSource::OTHER, percent, BonusSourceID());
		wound.turnsRemain = 1;
		wound.spellCasterOwner = owner;
		wound.description.appendTextID("new-horizons.championClass.primalist.wound");
		wound.description.replaceNumber(percent);
		nativeEvents::addBonus(context, *unit, wound, false);
	}
}
}

void followUp(ServerCallback & server, const CBattleInfoCallback & battle, BattleSide side, std::span<const BattleStackAttacked> injuries)
{
	const auto * hero = battle.battleGetFightingHero(side);
	if(!hero)
		return;
	int64_t dealt = 0;
	for(const auto & injury : injuries)
		if(const auto * unit = battle.battleGetUnitByID(injury.stackAttacked); unit && unit->unitSide() != side)
			dealt += std::max<int64_t>(0, injury.damageAmount);
	if(dealt <= 0)
		return;
	static const JsonNode parameters;
	static const CombatEventPayload payload;
	const nativeEvents::Context context{server, battle, nullptr, nullptr, parameters, payload};
	if(hero->hasBonusOfType(BonusType::SPELL_DAMAGE_MENDS_UNDEAD))
		mendUndead(context, side, dealt * hero->valOfBonuses(BonusType::SPELL_DAMAGE_MENDS_UNDEAD) / 100);
	if(hero->hasBonusOfType(BonusType::SPELL_OPENS_WOUNDS))
		openWounds(context, battle.sideToPlayer(side), hero->valOfBonuses(BonusType::SPELL_OPENS_WOUNDS), injuries);
}
}
