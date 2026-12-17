/* Part of VCMI. GPL-2.0-or-later; see license.txt and AUTHORS. */
#include "StdInc.h"
#include "NewHorizonsEarthsinger.h"
#include "CBattleInfoCallback.h"
#include "CObstacleInstance.h"
#include "Unit.h"
#include "IBattleState.h"
#include "ObstacleTriggerQueries.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../spells/ObstacleCasterProxy.h"
#include "../spells/NewHorizonsMagic.h"
#include "../spells/NewHorizonsFireWall.h"
#include "../spells/ISpellMechanics.h"
#include "../spells/Problem.h"
#include "../spells/CSpell.h"
#include "../networkPacks/PacksForClientBattle.h"

bool CBattleInfoCallback::handleObstacleTriggersForUnit(SpellCastEnvironment & spellEnv, const battle::Unit & unit, const BattleHexArray & passed) const
{
	return handleObstacleTriggersForUnitWithObstacles(spellEnv, &spellEnv, unit, getAllAffectedObstaclesByStack(&unit, passed));
}

bool CBattleInfoCallback::handleStationaryObstacleTriggersForUnit(SpellCastEnvironment & spellEnv,
	const battle::Unit & unit) const
{
	auto obstacles = getAllAffectedObstaclesByStack(&unit, {});
	std::erase_if(obstacles, [](const auto & obstacle)
	{
		const auto * spell = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());
		return spell && spell->ID == SpellID::QUICKSAND;
	});
	return handleObstacleTriggersForUnitWithObstacles(spellEnv, &spellEnv, unit, obstacles);
}

bool CBattleInfoCallback::handleObstacleTriggersForUnitAtPositions(SpellCastEnvironment & spellEnv,
	const battle::Unit & unit, const BattleHexArray & positions, const BattleHexArray & passed) const
{
	// Crossed footprints are transit positions, not committed landings. The
	// normal flying movement path calls the grounded helper only at its end.
	return handleObstacleTriggersForUnitWithObstacles(spellEnv, &spellEnv, unit,
		getAffectedObstaclesAtPositions(&unit, positions, passed), unit.hasBonusOfType(BonusType::FLYING));
}

bool CBattleInfoCallback::handleObstacleTriggersForUnitWithObstacles(ServerCallback & server, SpellCastEnvironment * nativeEnvironment,
	const battle::Unit & unit, const std::vector<std::shared_ptr<const CObstacleInstance>> & obstacles, bool airborneTransit) const
{
	if(!unit.alive())
		return false;
	bool movementStopped = false;
	for(const auto & obstacle : obstacles)
	{
		//helper info
		const SpellCreatedObstacle * spellObstacle = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());

		if(spellObstacle)
		{
			// A Land Mine or Fire Wall this unit is exempt from is neither revealed nor consumed.
			if(obstacleTriggers::exempt(*this, unit, *spellObstacle, airborneTransit))
				continue;
			const bool canonicalFireWall = newHorizonsMagic::rulesActive(getBattle()->getMagicRules())
				&& newHorizonsMagic::isFireWall(SpellID(spellObstacle->ID));

			auto revealObstacles = [&](const SpellCreatedObstacle & spellObstacle) -> void
			{
				// For the hidden spell created obstacles, e.g. QuickSand, it should be revealed after taking damage
				auto operation = ObstacleChanges::EOperation::UPDATE;
				if (spellObstacle.removeOnTrigger)
					operation = ObstacleChanges::EOperation::REMOVE;

				SpellCreatedObstacle changedObstacle = spellObstacle;
				changedObstacle.uniqueID = spellObstacle.uniqueID;
				changedObstacle.revealed = true;
				if(canonicalFireWall)
				{
					changedObstacle.lastTriggerUnit = static_cast<si32>(unit.unitId());
					changedObstacle.lastTriggerActivation = getBattle()->getActivationSerial();
				}

				BattleObstaclesChanged bocp;
				bocp.battleID = getBattle()->getBattleID();
				bocp.change = ObstacleChanges(spellObstacle.uniqueID, operation);
				changedObstacle.toInfo(bocp.change, operation);
				server.apply(bocp);
			};
			const bool shouldReveal = obstacleTriggers::reveals(*this, unit, *spellObstacle);
			if(obstacle->triggersEffects() && obstacle->getTrigger().hasValue())
				obstacleTriggers::withCast(*this, unit, *spellObstacle, [&](spells::BattleCast & cast, const battle::Target & target)
				{
					if(!shouldReveal) //hidden obstacle triggers effects after revealed
						return;
					revealObstacles(*spellObstacle);
					if(nativeEnvironment)
						cast.cast(nativeEnvironment, target);
					else
						cast.castEval(&server, target);
				});
			else if(shouldReveal)
				revealObstacles(*spellObstacle);
		}

		if(!unit.alive())
			return false;

		if(obstacleTriggers::stops(*obstacle, unit))
		{
			if(spellObstacle) newHorizonsEarthsinger::trap(server, *this, *spellObstacle, unit);
			movementStopped = true;
		}
	}

	return unit.alive() && !movementStopped;
}

bool CBattleInfoCallback::evaluateLandingObstacleTriggersForUnit(ServerCallback & server, const battle::Unit & unit) const
{
	return handleObstacleTriggersForUnitWithObstacles(server, nullptr, unit, getAllAffectedObstaclesByStack(&unit, {}));
}
