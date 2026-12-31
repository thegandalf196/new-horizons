/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../SpellDamageContext.h"
#include "Damage.h"
#include "../../NewHorizonsMetamagicOverflow.h"
#include "../../ISpellMechanics.h"
#include "../../CSpell.h"
#include "../../NewHorizonsImplosion.h"
#include "../../NewHorizonsInfernoSpecialties.h"
#include "../../RunicReturn.h"
#include "../../../battle/CUnitState.h"
#include "../../../combatScripts/nativeEvents/NativeEventCommon.h"
#include "../../../mapObjects/CGHeroInstance.h"
#include "../../../networkPacks/PacksForClientBattle.h"
#include "../../../networkPacks/SetStackEffect.h"
#include "../../../texts/MetaString.h"
#include "../../SpellHitNotes.h"
#include "../../../texts/CGeneralTextHandler.h"
#include "../../../texts/Languages.h"
#include "../../../GameLibrary.h"
#include <vstd/RNG.h>

namespace spells::effects::native
{
namespace
{
void implosionPull(const nativeEvents::Context & context, const Mechanics & mechanics, uint32_t id, BattleHex origin)
{
	if(!context.battle.getBattle() || !origin.isAvailable()) return;
	const auto profile = newHorizonsImplosion::rulesFor(context.battle.getBattle()->getMagicRules(), mechanics.getSpellId());
	if(!profile) return;
	for(const auto pulled : newHorizonsImplosion::pullOrder(context.battle, id, origin, profile->pullRadius))
	{
		const auto * unit = context.battle.battleGetUnitByID(pulled);
		if(!unit || !unit->alive() || unit->isGhost()) continue;
		const auto destination = newHorizonsImplosion::pullDestination(context.battle, *unit, origin);
		if(!destination) continue;
		const BattleHex fromPos = unit->getPosition();
		std::set<uint32_t> alreadyStruck;
		if(!context.server.resolveOpportunityAttacksOnLeave(
			context.battle.getBattle()->getBattleID(), pulled, fromPos.toInt(), destination->toInt(), alreadyStruck))
			continue;
		const auto * afterStrike = context.battle.battleGetUnitByID(pulled);
		if(!afterStrike || !afterStrike->alive() || afterStrike->hasBonusOfType(BonusType::BIND_EFFECT))
			continue;
		BattleStackMoved move;
		move.battleID = context.battle.getBattle()->getBattleID();
		move.stack = pulled;
		move.distance = 0;
		move.teleporting = true;
		move.displacementCause = BattleDisplacementCause::MAGICAL;
		move.tilesToMove.insert(*destination);
		context.server.apply(move);
	}
}

std::pair<int64_t, int64_t> beforeExecution(const Mechanics & mechanics, const battle::Unit & unit)
{
	auto copy = unit.acquireState();
	const auto health = copy->getAvailableHealth();
	const auto count = copy->getCount();
	auto amount = mechanics.adjustEffectValueBeforeExecution(&unit);
	std::optional<battle::VowCasualtyQuota> quota;
	const auto damageContext = previewSpellDamageContext(mechanics, unit, quota);
	copy->damageWithContext(amount, false, battle::DamageProvenance::SPELL, damageContext);
	return {health - copy->getAvailableHealth(), count - copy->getCount()};
}

std::string plural(const std::string & key, int64_t count)
{
	return Languages::getPluralFormTextID(LIBRARY->generaltexth->getPreferredLanguage(), static_cast<int32_t>(count), key);
}
}

std::pair<int64_t, int64_t> Damage::collateral(const nativeEvents::Context & context, const Mechanics * mechanics,
	const battle::Unit * primary, int64_t actualDamage) const
{
	const auto candidates = mechanics->getHandOfFateCollateralPool(primary);
	if(candidates.empty()) return {};
	const auto draw = [&]() { return candidates[context.server.getRNG()->nextInt(1, static_cast<int>(candidates.size())) - 1].unitValue; };
	const auto * recipient = draw();
	const auto * hero = mechanics->getHeroCaster();
	if(mechanics->usesNewHorizonsMagicV3() && hero && mechanics->getSpell()->getJsonKey() == "new-horizons:handOfFate"
		&& hero->hasActivePerk("new-horizons:chaosMagic", "new-horizons:chaosMagic.fateDealer"))
	{
		const auto * second = draw();
		const bool firstHostile = context.battle.battleGetOwner(recipient) != mechanics->getCasterColor();
		const bool secondHostile = context.battle.battleGetOwner(second) != mechanics->getCasterColor();
		if(firstHostile != secondHostile)
		{
			if(!firstHostile) recipient = second;
		}
		else if(context.server.getRNG()->nextInt(1, 2) == 2) recipient = second;
	}
	const int64_t spill = static_cast<int64_t>(std::floor(static_cast<double>(actualDamage) / 2));
	const auto name = nativeEvents::creatureName(recipient, recipient->getCount());
	const auto blocked = [&]()
	{
		MetaString message;
		message.appendTextID("new-horizons.combat.handOfFate.blocked");
		message.replaceTextID(name);
		message.replaceNumber(spill);
		nativeEvents::log(context, message);
	};
	if(!isValidTarget(mechanics, recipient) || !isReceptive(mechanics, recipient))
	{
		blocked();
		return {};
	}
	if(mechanics->wouldResist(recipient))
	{
		blocked();
		return {};
	}
	context.server.recordResolvedSpellRecipient(recipient->unitId());
	const int64_t adjusted = mechanics->adjustRecipientDamage(recipient, spill);
	const auto id = recipient->unitId();
	const auto clearFrozen = [&]()
	{
		if(mechanics->getSpell()->isMagical() && !indirect)
			if(const auto * current = context.battle.battleGetUnitByID(id)) nativeEvents::clearFrozen(context, *current);
	};
	if(adjusted <= 0)
	{
		clearFrozen();
		blocked();
		return {};
	}
	const auto damageContext = mechanics->spellDamageContext(*recipient);
	const auto result = nativeEvents::damage(context, *recipient, adjusted, mechanics->getUnitCaster(), true, nullptr, parameters["destroyRemains"].Bool(), false, nullptr, &damageContext);
	clearFrozen();
	MetaString message;
	message.appendTextID("new-horizons.combat.handOfFate.collateral");
	message.replaceTextID(name);
	message.replaceNumber(spill);
	message.replaceNumber(adjusted);
	message.replaceNumber(result.first);
	nativeEvents::log(context, message);
	return result;
}

namespace
{
int32_t arcPercent(const Mechanics & mechanics)
{
	const auto * hero = mechanics.isGenuineHeroCast() ? mechanics.getHeroCaster() : nullptr;
	return hero ? std::clamp(hero->valOfBonuses(BonusType::SPELL_ARC, BonusSubtypeID(mechanics.getSpellId())), 0, 100) : 0;
}

/// The strongest enemy of the caster next to the target; of equals the one that came first.
const battle::Unit * arcNeighbour(const nativeEvents::Context & context, const Mechanics & mechanics, const battle::Unit & target)
{
	const battle::Unit * result = nullptr;
	for(const auto * unit : context.battle.battleAdjacentUnits(&target))
	{
		if(!unit->isValidTarget(false) || context.battle.battleGetOwner(unit) == mechanics.getCasterColor()
			|| !mechanics.isReceptive(unit))
			continue;
		if(!result || unit->getAvailableHealth() > result->getAvailableHealth()
			|| (unit->getAvailableHealth() == result->getAvailableHealth() && unit->unitId() < result->unitId()))
			result = unit;
	}
	return result;
}
}

void Damage::arc(const nativeEvents::Context & context, const Mechanics * mechanics,
	const battle::Unit * neighbour, int32_t percent) const
{
	if(!neighbour || !neighbour->alive() || mechanics->wouldResist(neighbour))
		return;
	const int64_t whole = damageForTarget(0, mechanics, neighbour);
	const int64_t amount = whole / 100 * percent + whole % 100 * percent / 100;
	if(amount <= 0)
		return;
	context.server.recordResolvedSpellRecipient(neighbour->unitId());
	const auto damageContext = mechanics->spellDamageContext(*neighbour);
	const auto [damage, killed] = nativeEvents::damage(context, *neighbour, amount, mechanics->getUnitCaster(), true, nullptr,
		false, false, nullptr, &damageContext);
	if(const auto * current = context.battle.battleGetUnitByID(neighbour->unitId()))
		nativeEvents::clearFrozen(context, *current);
	nativeEvents::spellDamageLog(context, *mechanics->getSpellId().toSpell(), neighbour, damage, killed);
}

void Damage::echo(const nativeEvents::Context & context, const Mechanics * mechanics, const battle::Unit & target, int64_t damage) const
{
	const auto * hero = mechanics->isGenuineHeroCast() && !indirect ? mechanics->getHeroCaster() : nullptr;
	const int64_t percent = hero ? std::clamp(hero->valOfBonuses(BonusType::SPELL_ECHO, BonusSubtypeID(mechanics->getSpellId())), 0, 100) : 0;
	const auto * current = percent > 0 ? context.battle.battleGetUnitByID(target.unitId()) : nullptr;
	if(!current || !current->alive() || damage * percent < 100)
		return;
	const auto owner = mechanics->getCasterColor();
	const bool spent = !context.battle.battleGetUnitsIf([owner](const battle::Unit * unit)
	{
		return unit->hasBonus(Selector::type()(BonusType::SPELL_ECHO).And(CSelector([owner](const Bonus * bonus)
		{
			return bonus->source == BonusSource::OTHER && bonus->bonusOwner == owner;
		})));
	}).empty();
	if(spent)
		return;
	Bonus marker(BonusDuration::ONE_BATTLE, BonusType::SPELL_ECHO, BonusSource::OTHER,
		static_cast<int32_t>(std::min<int64_t>(damage * percent / 100, std::numeric_limits<int32_t>::max())), BonusSourceID());
	marker.bonusOwner = owner;
	SetStackEffect waiting;
	waiting.battleID = context.battle.getBattle()->getBattleID();
	waiting.toAdd.emplace_back(target.unitId(), std::vector<Bonus>{marker});
	context.server.apply(waiting);
}

void Damage::apply(ServerCallback * server, const Mechanics * mechanics, const Target & target) const
{
	const nativeEvents::Context context{*server, *mechanics->battle(), nullptr, nullptr, parameters, {}};
	const bool describeChanges = server->describeChanges();
	const bool daggers = mechanics->getSpell()->getJsonKey() == "new-horizons:stormOfDaggers";
	const bool reaper = mechanics->getSpell()->getJsonKey() == "new-horizons:soulReaper";
	const battle::Unit * first = nullptr;
	bool multiple = false;
	const int32_t arcShare = target.size() == 1 ? arcPercent(*mechanics) : 0;
	const auto * arcTarget = arcShare > 0 && target.front().unitValue
		? arcNeighbour(context, *mechanics, *target.front().unitValue) : nullptr;
	int64_t totalDamage = 0, totalKilled = 0, ordinaryDamage = 0, ordinaryKilled = 0, executedKilled = 0;
	for(size_t index = 0; index < target.size(); ++index)
	{
		const auto * unit = target[index].unitValue;
		if(!unit || !unit->alive()) continue;
		if(infernoSpellSpecialties::bloodfireProtects(*mechanics, *unit))
		{
			infernoSpellSpecialties::applyFireballRider(*server, *mechanics, *unit);
			continue;
		}
		const auto id = unit->unitId();
		server->recordResolvedSpellRecipient(id);
		const auto origin = unit->getPosition();
		const auto amount = damageForTarget(index, mechanics, unit);
		const bool killBy = parameters["killByPercentage"].Bool() || parameters["killByCount"].Bool();
		std::optional<newHorizonsRunicReturn::Pending> runicReturn;
		if(!killBy)
			runicReturn = newHorizonsRunicReturn::prepare(*mechanics, *unit, amount);
		const auto baseline = describeChanges && reaper ? beforeExecution(*mechanics, *unit) : std::pair<int64_t, int64_t>{};
		newHorizonsMetamagic::OverflowPrimaryDamage witness;
		const auto damageContext = mechanics->spellDamageContext(*unit);
		const auto [damage, killed] = nativeEvents::damage(context, *unit, amount, mechanics->getUnitCaster(), true, nullptr, parameters["destroyRemains"].Bool(), false, &witness, &damageContext);
		infernoSpellSpecialties::applyFireballRider(*server, *mechanics, *unit);
		if(runicReturn)
			newHorizonsRunicReturn::deal(context, *mechanics, *unit, *runicReturn);
		if(!indirect && mechanics->isGenuineHeroCast())
			server->recordMetamagicOverflowPrimary(witness);
		if(mechanics->getSpell()->isMagical() && !indirect)
		{
			if(const auto * current = context.battle.battleGetUnitByID(id)) nativeEvents::clearFrozen(context, *current);
			implosionPull(context, *mechanics, id, origin);
		}
		const auto extra = parameters["handOfFate"].Bool()
			? collateral(context, mechanics, unit, damage) : std::pair<int64_t, int64_t>{};
		if(index == 0)
			echo(context, mechanics, *unit, damage);
		if(!describeChanges) continue;
		if(damage == 0 && extra.first == 0)
			if(const auto reason = spellHitNotes::zeroDamage(*mechanics, *unit); reason.any())
				nativeEvents::log(context, spellHitNotes::logLine(reason, *unit));
		if(daggers)
		{
			MetaString message;
			message.appendRawString("Storm of Daggers deals %d damage to %s.");
			message.replaceTextID(nativeEvents::creatureName(unit, unit->getCount()));
			message.replaceNumber(damage);
			nativeEvents::log(context, message);
			nativeEvents::perish(context, unit, killed);
		}
		if(first) multiple = true;
		else first = unit;
		totalDamage += damage + extra.first;
		totalKilled += killed + extra.second;
		if(extra.first > 0) multiple = true;
		if(reaper && killed > baseline.second)
		{
			ordinaryDamage += baseline.first;
			ordinaryKilled += baseline.second;
			executedKilled += killed - baseline.second;
		}
	}
	if(describeChanges && !daggers && first && totalDamage > 0)
		describe(context, mechanics, first, totalKilled, totalDamage, multiple, ordinaryKilled, ordinaryDamage, executedKilled);
	arc(context, mechanics, arcTarget, arcShare);
}

void Damage::describe(const nativeEvents::Context & context, const Mechanics * mechanics, const battle::Unit * first,
	int64_t kills, int64_t damage, bool multiple, int64_t ordinaryKills, int64_t ordinaryDamage, int64_t executedKills) const
{
	const auto * spell = mechanics->getSpellId().toSpell();
	const auto key = spell->getJsonKey();
	MetaString message;
	if(key.find("deathStare") != std::string::npos && !multiple)
	{
		message.appendTextID(kills > 1 ? "core.genrltxt.119" : "core.genrltxt.118");
		message.replaceTextID(nativeEvents::creatureName(first, kills > 1 ? 0 : 1));
		message.replaceTextID(mechanics->getCasterNameTextID());
		if(kills > 1) message.replaceNumber(kills);
	}
	else if(key.find("accurateShot") != std::string::npos && !multiple)
	{
		message.appendTextID(plural("vcmi.battleWindow.accurateShot.resultDescription", kills));
		message.replaceTextID(nativeEvents::creatureName(first, static_cast<int>(kills)));
		message.replaceNumber(kills);
	}
	else if(key.find("thunderbolt") != std::string::npos && !multiple)
	{
		message.appendTextID("core.genrltxt.367");
		message.replaceTextID(nativeEvents::creatureName(first, 0));
		nativeEvents::log(context, message);
		message = MetaString();
		message.appendTextID("core.genrltxt.343");
		message.replaceNumber(damage);
	}
	else if(key == "new-horizons:soulReaper" && executedKills > 0 && !multiple)
	{
		nativeEvents::spellDamageLog(context, *spell, first, ordinaryDamage, ordinaryKills);
		message.appendTextID(plural("new-horizons.combat.soulReaper.execute", executedKills));
		message.replaceTextID(nativeEvents::creatureName(first, static_cast<int>(executedKills)));
		message.replaceNumber(executedKills);
	}
	else
	{
		nativeEvents::spellDamageLog(context, *spell, multiple ? nullptr : first, damage, kills);
		return;
	}
	nativeEvents::log(context, message);
}
}
