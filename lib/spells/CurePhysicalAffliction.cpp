/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CurePhysicalAffliction.h"
#include "../battle/NewHorizonsBeasts.h"
#include "NewHorizonsMagic.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/CUnitState.h"
#include "../battle/PhysicalPoison.h"
#include "../networkPacks/SetStackEffect.h"
#include "../networkPacks/PacksForClientBattle.h"
#include "../texts/MetaString.h"
#include <vcmi/ServerCallback.h>
#include <algorithm>
#include "../battle/NewHorizonsFrozen.h"
#include "../battle/NewHorizonsGraveDust.h"
#include "../battle/NewHorizonsStun.h"
#include "../battle/NewHorizonsAttackControllers.h"
#include "../battle/PhysicalAffliction.h"
#include "../battle/Unit.h"
#include "../bonuses/BonusList.h"
#include <stdexcept>
namespace spells::curePhysical
{
bool livingTarget(const battle::Unit * unit)
{
	return unit && unit->isValidTarget(false) && unit->alive()
		&& !unit->hasBonusOfType(BonusType::UNDEAD)
		&& !unit->hasBonusOfType(BonusType::NON_LIVING)
		&& !unit->hasBonusOfType(BonusType::MECHANICAL)
		&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON);
}

bool validKind(const std::string_view kind)
{
	return kind == "frozen" || kind == "graveDust" || kind == "stun" || kind == "cripple" || kind == "parasites";
}
std::vector<Bonus> graveDustRemoval(const battle::Unit & unit)
{
	const auto reserved = unit.getUnstackedBonuses(CSelector([](const Bonus * bonus)
	{
		return bonus && newHorizonsGraveDust::isReservedSource(*bonus);
	}));
	if(!reserved) throw std::invalid_argument("Invalid Grave Dust provenance");
	if(!reserved->empty()) newHorizonsGraveDust::validateUnitGroup(unit);
	for(const auto & affliction : physicalAfflictions::enumerate(unit))
		if(affliction.kind == "graveDust")
		{
			return physicalAfflictions::removalPlan(unit, affliction);
		}
	return {};
}
bool present(const JsonNode & rules, const battle::Unit & unit, const std::string_view kind)
{
	if(kind == "frozen") return newHorizonsFrozen::enabled(rules) && newHorizonsFrozen::isFrozen(unit);
	if(kind == "graveDust") return !graveDustRemoval(unit).empty();
	if(kind == "cripple") return !newHorizonsAttackControllers::crippleRemoval(unit).empty();
	if(kind == "stun") return newHorizonsStun::isStunned(unit);
	if(kind == "parasites") return !hazardousBeasts::infestationRecords(unit).empty();
	return false;
}

std::vector<std::string> eligibleKinds(const JsonNode & rules, const battle::Unit * unit)
{
	std::vector<std::string> result;
	if(!livingTarget(unit) || !newHorizonsMagic::cureEnabled(rules, SpellID::CURE))
		return result;
	for(const auto spell : newHorizonsMagic::cureAfflictions(rules, unit))
		result.emplace_back(spell == SpellID::POISON ? "poison" : "disease");
	for(const auto kind : {"frozen", "graveDust", "stun", "cripple", "parasites"})
		if(present(rules, *unit, kind))
			result.emplace_back(kind);
	std::sort(result.begin(), result.end());
	result.erase(std::unique(result.begin(), result.end()), result.end());
	return result;
}

std::string displayName(const std::string_view kind)
{
	if(kind == "poison") return "Poison";
	if(kind == "disease") return "Disease";
	if(kind == "frozen") return "Frozen";
	if(kind == "graveDust") return "Grave Dust";
	if(kind == "stun") return "Stun";
	if(kind == "cripple") return "Cripple";
	if(kind == "parasites") return "Parasites";
	throw std::invalid_argument("Unsupported Cure physical affliction");
}

void applyRemoval(ServerCallback & server, const CBattleInfoCallback & battle,
	const battle::Unit & unit, const std::string_view kind)
{
	const auto choices = eligibleKinds(battle.getBattle()->getMagicRules(), &unit);
	if(std::ranges::find(choices, kind) == choices.end())
		throw std::invalid_argument("Cure outcome is no longer eligible");
	SetStackEffect removed;
	removed.battleID = battle.getBattle()->getBattleID();
	std::vector<Bonus> bonuses;
	bool clearStoredPoison = false;
	if(kind == "parasites") // Parasitism's infestation is the flies' hidden records, not a marked affliction
		bonuses = hazardousBeasts::infestationRecords(unit);
	for(const auto & affliction : physicalAfflictions::enumerate(unit))
		if(affliction.kind == kind)
		{
			clearStoredPoison = clearStoredPoison || affliction.storedPoison;
			const auto group = physicalAfflictions::removalPlan(unit, affliction);
			bonuses.insert(bonuses.end(), group.begin(), group.end());
		}
	if(!bonuses.empty())
	{
		removed.toRemove.emplace_back(unit.unitId(), std::move(bonuses));
		server.apply(removed);
	}
	if(clearStoredPoison)
	{
		auto state = unit.acquireState();
		physicalPoison::clear(state.get());
		BattleUnitsChanged changed;
		changed.battleID = battle.getBattle()->getBattleID();
		UnitChanges update(unit.unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		changed.changedStacks.push_back(std::move(update));
		server.apply(changed);
	}
	server.recordResolvedSpellRecipient(unit.unitId());
	if(server.describeChanges())
	{
		BattleLogMessage message;
		message.battleID = battle.getBattle()->getBattleID();
		MetaString line;
		line.appendRawString("Cure removes " + displayName(kind) + " from ");
		line.appendName(unit.creatureId(), unit.getCount());
		line.appendRawString(".");
		message.lines.push_back(std::move(line));
		server.apply(message);
	}
}

}
