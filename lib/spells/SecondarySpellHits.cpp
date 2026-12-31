/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SecondarySpellHits.h"

#include "CSpell.h"
#include "ISpellMechanics.h"
#include "MirrorScales.h"
#include "NewHorizonsMetamagicOverflow.h"
#include "SpellDamageContext.h"
#include "effects/native/Damage.h"
#include "../CStack.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/CUnitState.h"
#include "../battle/IBattleState.h"
#include "../battle/RedemptionEvent.h"
#include "../battle/resistance/DamageClassification.h"
#include "../combatScripts/nativeEvents/NativeEventCommon.h"
#include "../entities/hero/LentPerks.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/PacksForClientBattle.h"
#include <vstd/RNG.h>

namespace secondarySpellHits
{
namespace
{
int64_t secondHitDamage(const spells::Mechanics & mechanics, const battle::Unit & unit, int32_t share)
{
	const auto * damage = mechanics.findEffect<spells::effects::native::Damage>();
	if(!damage || unit.isInvincible() || damage->filterTarget(&mechanics, {spells::Destination(&unit)}).empty())
		return 0;
	const int64_t whole = damage->damageForTarget(0, &mechanics, &unit);
	return whole / 100 * share + whole % 100 * share / 100;
}

const battle::Unit * secondTargetOf(const spells::Mechanics & mechanics, const spells::Target & aim)
{
	const auto * primary = newHorizonsMetamagic::aimedUnit(mechanics, aim);
	if(!primary || !primary->alive() || mechanics.battle()->battleGetOwner(primary) == mechanics.getCasterColor())
		return nullptr;
	return newHorizonsMetamagic::nearestOtherEnemy(mechanics, *primary);
}
}

BattleStackAttacked prepared(ServerCallback & server, const CBattleInfoCallback & battle,
	const spells::Mechanics & mechanics, const battle::Unit & target, int64_t damage)
{
	BattleStackAttacked hit;
	hit.stackAttacked = target.unitId();
	hit.attackerID = -1;
	hit.damageAmount = damage;
	auto copy = target.acquireState();
	const auto damageContext = mechanics.spellDamageContext(target);
	CStack::prepareAttacked(hit, *server.getRNG(), copy, battle::damageKind(damageContext), false, false, battle::DamageProvenance::SPELL, nullptr, &damageContext);
	// Existing injury presentation replays this spell's impact, including
	// custom Force Lance visuals, without publishing another spell cast.
	hit.flags |= BattleStackAttacked::SECONDARY | BattleStackAttacked::SPELL_HIT_EFFECT;
	hit.spellID = mechanics.getSpell()->getId();
	if(damageContext.redemption)
		damageContext.redemption->record(battle, std::span<const BattleStackAttacked>(&hit, 1));
	return hit;
}

void publish(ServerCallback & server, const CBattleInfoCallback & battle, StacksInjured & hits)
{
	if(hits.stacks.empty())
		return;
	server.apply(hits);
	static const JsonNode parameters;
	static const CombatEventPayload payload;
	const nativeEvents::Context context{server, battle, nullptr, nullptr, parameters, payload};
	for(const auto & hit : hits.stacks)
		if(const auto * current = battle.battleGetUnitByID(hit.stackAttacked))
			nativeEvents::clearFrozen(context, *current);
}

int32_t percent(const spells::Mechanics & mechanics)
{
	const auto * hero = mechanics.isGenuineHeroCast() && !mechanics.getAutomaticHeroCast().automatic()
		? mechanics.getHeroCaster() : nullptr;
	if(!hero)
		return 0;
	const BonusSubtypeID spell(mechanics.getSpellId());
	return std::clamp(hero->valOfBonuses(BonusType::SPELL_SECOND_TARGET, spell)
		+ newHorizonsLentPerks::bonusValue(*hero, BonusType::SPELL_SECOND_TARGET, spell), 0, 100);
}

std::optional<SecondHit> forecast(const spells::Mechanics & mechanics, const spells::Target & aim)
{
	const int32_t share = percent(mechanics);
	const auto * target = share > 0 ? secondTargetOf(mechanics, aim) : nullptr;
	if(!target || newHorizonsMirrorScales::turnedTo(mechanics, *newHorizonsMetamagic::aimedUnit(mechanics, aim)))
		return std::nullopt;
	SecondHit result;
	result.recipient = target->unitId();
	result.damage = secondHitDamage(mechanics, *target, share);
	if(result.damage <= 0)
		return std::nullopt;
	const auto copy = target->acquireState();
	std::optional<battle::VowCasualtyQuota> quota;
	const auto damageContext = spells::previewSpellDamageContext(mechanics, *target, quota);
	copy->damageWithContext(result.damage, false, battle::DamageProvenance::SPELL, damageContext);
	result.killed = target->getCount() - copy->getCount();
	result.destroyed = !copy->alive();
	return result;
}

std::optional<uint32_t> chooseSecondTarget(const spells::Mechanics & mechanics, const spells::Target & aim,
	const spells::effects::Effects::EffectsToApply & effects)
{
	const auto * target = percent(mechanics) > 0 ? secondTargetOf(mechanics, aim) : nullptr;
	if(!target)
		return std::nullopt;
	// A turned spell reaches another stack than the one aimed at, and a refused one reaches none.
	const auto primary = newHorizonsMetamagic::aimedUnit(mechanics, aim)->unitId();
	for(const auto & [effect, targets] : effects)
		if(dynamic_cast<const spells::effects::native::Damage *>(effect))
			for(const auto & destination : targets)
				if(destination.unitValue && destination.unitValue->unitId() == primary)
					return target->unitId();
	return std::nullopt;
}

void strikeSecondTarget(ServerCallback & server, const CBattleInfoCallback & battle, const spells::Mechanics & mechanics,
	uint32_t recipient)
{
	const auto * target = battle.battleGetUnitByID(recipient);
	const auto damage = target && target->alive() ? secondHitDamage(mechanics, *target, percent(mechanics)) : 0;
	if(damage <= 0)
		return;
	StacksInjured packet;
	packet.battleID = battle.getBattle()->getBattleID();
	packet.stacks.push_back(prepared(server, battle, mechanics, *target, damage));
	publish(server, battle, packet);
	static const JsonNode parameters;
	static const CombatEventPayload payload;
	const nativeEvents::Context context{server, battle, nullptr, nullptr, parameters, payload};
	const auto & hit = packet.stacks.front();
	nativeEvents::spellDamageLog(context, *mechanics.getSpellId().toSpell(), target, hit.damageAmount, hit.killedAmount);
}
}
