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
namespace
{
/// The undead stack of the side that lost the most Health, with the Health it misses; null when none lost any.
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

void mendUndead(const nativeEvents::Context & context, const FollowUp & followUp)
{
	const auto * unit = followUp.mended;
	const auto [healed, raised] = nativeEvents::heal(context, *unit, followUp.mendedHealth, EHealLevel::RESURRECT, EHealPower::PERMANENT);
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

void openWound(const nativeEvents::Context & context, PlayerColor owner, const battle::Unit & unit, int percent)
{
	Bonus wound(BonusDuration::N_TURNS, BonusType::SPELL_WOUND, BonusSource::OTHER, percent, BonusSourceID());
	wound.turnsRemain = 1;
	wound.spellCasterOwner = owner;
	wound.description.appendTextID("new-horizons.championClass.primalist.wound");
	wound.description.replaceNumber(percent);
	nativeEvents::addBonus(context, unit, wound, false);
}
}

FollowUp plan(const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero, std::span<const Hit> hits)
{
	FollowUp result;
	int64_t dealt = 0;
	for(const auto & hit : hits)
		if(hit.unit->unitSide() != side)
			dealt += std::max<int64_t>(0, hit.damage);
	if(dealt <= 0)
		return result;
	if(const int64_t health = dealt * hero.valOfBonuses(BonusType::SPELL_DAMAGE_MENDS_UNDEAD) / 100; health > 0)
	{
		int64_t missing = 0;
		result.mended = mostWoundedUndead(battle, side, missing);
		result.mendedHealth = std::min(health, missing);
	}
	result.woundPercent = hero.valOfBonuses(BonusType::SPELL_OPENS_WOUNDS);
	if(result.woundPercent <= 0)
		return result;
	// One mark holds until the round ends; a second hit in the same round adds nothing.
	const auto owner = battle.sideToPlayer(side);
	for(const auto & hit : hits)
		if(hit.damage > 0 && hit.survives && !hit.unit->isGhost() && battle.battleGetOwner(hit.unit) != owner
			&& !hit.unit->hasBonusOfType(BonusType::SPELL_WOUND) && !vstd::contains(result.wounded, hit.unit))
			result.wounded.push_back(hit.unit);
	return result;
}

void followUp(ServerCallback & server, const CBattleInfoCallback & battle, BattleSide side, std::span<const BattleStackAttacked> injuries)
{
	const auto * hero = battle.battleGetFightingHero(side);
	if(!hero)
		return;
	std::vector<Hit> hits;
	for(const auto & injury : injuries)
		if(const auto * unit = battle.battleGetUnitByID(injury.stackAttacked))
			hits.push_back({unit, injury.damageAmount, unit->alive()});
	const auto result = plan(battle, side, *hero, hits);
	static const JsonNode parameters;
	static const CombatEventPayload payload;
	const nativeEvents::Context context{server, battle, nullptr, nullptr, parameters, payload};
	if(result.mended)
		mendUndead(context, result);
	for(const auto * unit : result.wounded)
		openWound(context, battle.sideToPlayer(side), *unit, result.woundPercent);
}
}
