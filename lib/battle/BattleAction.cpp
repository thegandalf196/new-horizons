/*
 * BattleAction.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "BattleAction.h"
#include "Unit.h"
#include "CBattleInfoCallback.h"

void BattleAction::validatePhysicalCureSerialization(bool requestEnvelope) const
{
	if(spellCurePhysicalAffliction.empty())
		return;
	if(spellCurePhysicalAffliction != "frozen" && spellCurePhysicalAffliction != "graveDust")
		throw std::runtime_error(requestEnvelope
			? "Invalid physical Cure selection in action request" : "Invalid physical Cure selection");
}

static const int32_t INVALID_UNIT_ID = -1000;

BattleAction::BattleAction():
	side(BattleSide::NONE),
	stackNumber(-1),
	actionType(EActionType::NO_ACTION)
{
}

BattleAction BattleAction::makeNoAction(const battle::Unit * stack)
{
	if(!stack)
		throw std::invalid_argument("Can not create a no-op for a missing stack");
	BattleAction action;
	action.side = stack->unitSide();
	action.stackNumber = stack->unitId();
	action.actionType = EActionType::NO_ACTION;
	return action;
}

BattleAction BattleAction::makeHeal(const battle::Unit * healer, const battle::Unit * healed)
{
	BattleAction ba;
	ba.side = healer->unitSide();
	ba.actionType = EActionType::STACK_HEAL;
	ba.stackNumber = healer->unitId();
	ba.aimToUnit(healed);
	return ba;
}

BattleAction BattleAction::makeDefend(const battle::Unit * stack)
{
	BattleAction ba;
	ba.side = stack->unitSide();
	ba.actionType = EActionType::DEFEND;
	ba.stackNumber = stack->unitId();
	return ba;
}

BattleAction BattleAction::makeMeleeAttack(const battle::Unit * stack, const BattleHex & destination, const BattleHex & attackFrom, bool returnAfterAttack)
{
	BattleAction ba;
	ba.side = stack->unitSide(); //FIXME: will it fail if stack mind controlled?
	ba.actionType = EActionType::WALK_AND_ATTACK;
	ba.stackNumber = stack->unitId();
	ba.aimToHex(attackFrom);
	ba.aimToHex(destination);
	if(returnAfterAttack && stack->hasBonusOfType(BonusType::RETURN_AFTER_STRIKE))
		ba.aimToHex(stack->getPosition());
	return ba;
}

/// This is for cases where target hex does not matter (for example berserk spell) and we did not calculate it (for example we only calculated closest attackable hex of two hex unit)
BattleAction BattleAction::makeMeleeAttack(const battle::Unit * stack, const battle::Unit * target, const BattleHex & attackFrom, bool returnAfterAttack)
{
	BattleAction ba;
	ba.side = stack->unitSide(); //FIXME: will it fail if stack mind controlled?
	ba.actionType = EActionType::WALK_AND_ATTACK;
	ba.stackNumber = stack->unitId();
	ba.aimToHex(attackFrom);
	ba.aimToUnit(target);
	if(returnAfterAttack && stack->hasBonusOfType(BonusType::RETURN_AFTER_STRIKE))
		ba.aimToHex(stack->getPosition());
	return ba;
}

BattleAction BattleAction::makeWait(const battle::Unit * stack)
{
	BattleAction ba;
	ba.side = stack->unitSide();
	ba.actionType = EActionType::WAIT;
	ba.stackNumber = stack->unitId();
	return ba;
}

BattleAction BattleAction::makeShotAttack(const battle::Unit * shooter, const battle::Unit * target)
{
	BattleAction ba;
	ba.side = shooter->unitSide();
	ba.actionType = EActionType::SHOOT;
	ba.stackNumber = shooter->unitId();
	ba.aimToUnit(target);
	return ba;
}

BattleAction BattleAction::makeCreatureSpellcast(const battle::Unit * stack, const battle::Target & target, const SpellID & spellID)
{
	BattleAction ba;
	ba.actionType = EActionType::MONSTER_SPELL;
	ba.spell = spellID;
	ba.setTarget(target);
	ba.side = stack->unitSide();
	ba.stackNumber = stack->unitId();
	return ba;
}

BattleAction BattleAction::makeWalkAndCast(const battle::Unit * stack, const BattleHex & castFrom, const battle::Unit * target, const SpellID & spellID)
{
	BattleAction ba;
	ba.actionType = EActionType::WALK_AND_CAST;
	ba.spell = spellID;
	ba.side = stack->unitSide();
	ba.stackNumber = stack->unitId();
	ba.aimToHex(castFrom);
	ba.aimToUnit(target);
	return ba;
}

BattleAction BattleAction::makeMove(const battle::Unit * stack, const BattleHex & dest)
{
	BattleAction ba;
	ba.side = stack->unitSide();
	ba.actionType = EActionType::WALK;
	ba.stackNumber = stack->unitId();
	ba.aimToHex(dest);
	return ba;
}

BattleAction BattleAction::makeEndOFTacticPhase(BattleSide side)
{
	BattleAction ba;
	ba.side = side;
	ba.actionType = EActionType::END_TACTIC_PHASE;
	return ba;
}

BattleAction BattleAction::makeSurrender(BattleSide side)
{
	BattleAction ba;
	ba.side = side;
	ba.actionType = EActionType::SURRENDER;
	return ba;
}

BattleAction BattleAction::makeRetreat(BattleSide side)
{
	BattleAction ba;
	ba.side = side;
	ba.actionType = EActionType::RETREAT;
	return ba;
}

BattleAction BattleAction::makeHeroCommand(BattleSide side, HeroCommand command)
{
	BattleAction action;
	action.side = side;
	action.actionType = EActionType::HERO_COMMAND;
	action.command = command;
	action.stackNumber = side == BattleSide::ATTACKER ? -1 : -2;
	return action;
}

BattleAction BattleAction::makeTargetedHeroCommand(BattleSide side, HeroCommand command, uint32_t targetUnitId)
{
	if((command != HeroCommand::FOCUS_FIRE && command != HeroCommand::FLANK && command != HeroCommand::SECOND_WIND)
		|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		|| targetUnitId > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
		throw std::invalid_argument("Invalid targeted hero command identity");
	auto action = makeHeroCommand(side, command);
	action.target.push_back({static_cast<int32_t>(targetUnitId), BattleHex::INVALID});
	return action;
}

BattleAction BattleAction::makePairedHeroCommand(BattleSide side, HeroCommand command,
	uint32_t firstUnitId, uint32_t secondUnitId)
{
	if(command != HeroCommand::PROTECT
		|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		|| firstUnitId > static_cast<uint32_t>(std::numeric_limits<int32_t>::max())
		|| secondUnitId > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
		throw std::invalid_argument("Invalid paired hero command identity");
	auto action = makeHeroCommand(side, command);
	action.target.push_back({static_cast<int32_t>(firstUnitId), BattleHex::INVALID});
	action.target.push_back({static_cast<int32_t>(secondUnitId), BattleHex::INVALID});
	return action;
}

static std::string actionTypeName(EActionType type)
{
	switch(type)
	{
	case EActionType::NO_ACTION: return "no action";
	case EActionType::END_TACTIC_PHASE: return "end deployment";
	case EActionType::RETREAT: return "retreat";
	case EActionType::SURRENDER: return "surrender";
	case EActionType::HERO_SPELL: return "hero spell";
	case EActionType::WALK: return "walk";
	case EActionType::WAIT: return "wait";
	case EActionType::DEFEND: return "defend";
	case EActionType::WALK_AND_ATTACK: return "walk and attack";
	case EActionType::SHOOT: return "shoot";
	case EActionType::CATAPULT: return "catapult";
	case EActionType::MONSTER_SPELL: return "creature spell";
	case EActionType::BAD_MORALE: return "bad morale";
	case EActionType::STACK_HEAL: return "heal";
	case EActionType::WALK_AND_CAST: return "walk and cast";
	case EActionType::HERO_COMMAND: return "hero command";
	case EActionType::DEMONIC_GATING: return "Demonic Gate";
	}
	return std::to_string(static_cast<int>(type));
}

std::string BattleAction::toString() const
{
	std::stringstream targetStream;

	for(const DestinationInfo & info : target)
	{
		if(info.unitValue == INVALID_UNIT_ID)
		{
			targetStream << info.hexValue;
		}
		else
		{
			targetStream << info.unitValue;
			targetStream << "@";
			targetStream << info.hexValue;
		}
		targetStream << ",";
	}

	boost::format fmt("{BattleAction: side '%d', stackNumber '%d', actionType '%s', actionSubtype '%d', target {%s}%s}");
	fmt % static_cast<int>(side) % stackNumber % actionTypeName(actionType) % spell.getNum() % targetStream.str()
		% (spellFireWallDirection == BattleHex::NONE ? std::string() : ", direction " + std::to_string(static_cast<int>(spellFireWallDirection)));
	return fmt.str();
}

void BattleAction::aimToHex(const BattleHex & destination)
{
	DestinationInfo info;
	info.hexValue = destination;
	info.unitValue = INVALID_UNIT_ID;

	target.push_back(info);
}

void BattleAction::aimToUnit(const battle::Unit * destination)
{
	DestinationInfo info;
	info.hexValue = destination->getPosition();
	info.unitValue = destination->unitId();

	target.push_back(info);
}

battle::Target BattleAction::getTarget(const CBattleInfoCallback * cb) const
{
	battle::Target ret;

	for(const auto & destination : target)
	{
		if(destination.unitValue == INVALID_UNIT_ID)
			ret.emplace_back(destination.hexValue);
		else
			ret.emplace_back(cb->battleGetUnitByID(destination.unitValue));
	}

	return ret;
}

void BattleAction::setTarget(const battle::Target & target_)
{
	target.clear();
	for(const auto & destination : target_)
	{
		if(destination.unitValue == nullptr)
			aimToHex(destination.hexValue);
		else
			aimToUnit(destination.unitValue);
	}
}

bool BattleAction::isUnitAction() const
{
	static const std::array actions = {
		EActionType::NO_ACTION,
		EActionType::WALK,
		EActionType::WAIT,
		EActionType::DEFEND,
		EActionType::WALK_AND_ATTACK,
		EActionType::SHOOT,
		EActionType::CATAPULT,
		EActionType::MONSTER_SPELL,
		EActionType::BAD_MORALE,
		EActionType::STACK_HEAL,
		EActionType::WALK_AND_CAST,
		EActionType::DEMONIC_GATING
	};
	return vstd::contains(actions, actionType);
}

bool BattleAction::isSpellAction() const
{
	static const std::array<EActionType, 3> actions = {
		EActionType::HERO_SPELL,
		EActionType::MONSTER_SPELL,
		EActionType::WALK_AND_CAST
	};
	return vstd::contains(actions, actionType);
}

bool BattleAction::isBattleEndAction() const
{
	static const std::array<EActionType, 2> actions = {
		EActionType::RETREAT,
		EActionType::SURRENDER
	};
	return vstd::contains(actions, actionType);
}

bool BattleAction::isTacticsAction() const
{
	static const std::array<EActionType, 9> actions = {
		EActionType::WALK,
		EActionType::END_TACTIC_PHASE,
		EActionType::RETREAT,
		EActionType::SURRENDER
	};
	return vstd::contains(actions, actionType);
}

std::ostream & operator<<(std::ostream & os, const BattleAction & ba)
{
	os << ba.toString();
	return os;
}
