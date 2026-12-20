/* Part of VCMI engine. GPL-2.0-or-later; see license.txt and AUTHORS. */
#include "StdInc.h"
#include "DefenceBehaviorUtils.h"
#include "../Engine/Nullkiller.h"
#include "../Goals/BuyArmy.h"

namespace NK2AI
{
namespace Goals
{
	uint64_t estimateTownFortificationDefence(const CGTownInstance & town, bool hasDefenders)
	{
		if(!hasDefenders)
			return 0;

		if(town.fortLevel() == CGTownInstance::CASTLE)
			return 10000;

		if(town.fortLevel() == CGTownInstance::CITADEL)
			return 4000;

		return 0;
	}

	uint64_t estimateTownDefence(const CGTownInstance & town, const CGHeroInstance * committedDefender)
	{
		uint64_t result = town.getArmyStrength();

		if(committedDefender)
			result = std::max(result, committedDefender->getTotalStrength());

		return result + estimateTownFortificationDefence(town, committedDefender && result > 0);
	}

	bool isTownDefenceSufficient(uint64_t defenceStrength, const HitMapInfo & threat, float safeAttackRatio)
	{
		if(threat.danger == 0)
			return true;

		const auto requiredDefence = threat.turn == 0 ? static_cast<float>(threat.danger) : threat.danger * safeAttackRatio;

		return defenceStrength >= requiredDefence;
	}

	bool shouldLockTownDefender(const CGTownInstance & town, const CGHeroInstance & defender, const HitMapInfo & threat, float safeAttackRatio)
	{
		if(threat.danger == 0 || threat.turn > 1)
			return false;

		if(isTownDefenceSufficient(estimateTownDefence(town, nullptr), threat, safeAttackRatio))
			return false;

		return isTownDefenceSufficient(estimateTownDefence(town, &defender), threat, safeAttackRatio);
	}

	int countTownThreatsCoveredByDefender(const CGTownInstance & town, const CGHeroInstance & defender, const std::vector<HitMapInfo> & threats, float safeAttackRatio)
	{
		int result = 0;
		const auto townDefence = estimateTownDefence(town, nullptr);
		const auto defenceWithHero = estimateTownDefence(town, &defender);

		for(const auto & threat : threats)
		{
			if(threat.danger == 0 || threat.turn > 1)
				continue;

			if(isTownDefenceSufficient(townDefence, threat, safeAttackRatio))
				continue;

			if(isTownDefenceSufficient(defenceWithHero, threat, safeAttackRatio))
				++result;
		}

		return result;
	}

	bool isHeroRequiredForTownDefence(const CGTownInstance & town, const CGHeroInstance & defender, const std::vector<HitMapInfo> & threats, float safeAttackRatio)
	{
		return countTownThreatsCoveredByDefender(town, defender, threats, safeAttackRatio) > 0;
	}

	bool shouldReserveTownDefender(const CGTownInstance & town, const CGHeroInstance & defender, const std::vector<HitMapInfo> & threats, float safeAttackRatio)
	{
		const auto townDefence = estimateTownDefence(town, nullptr);
		const auto defenceWithHero = estimateTownDefence(town, &defender);

		if(defenceWithHero <= townDefence)
			return false;

		for(const auto & threat : threats)
		{
			if(threat.danger == 0 || threat.turn > 1)
				continue;

			if(!isTownDefenceSufficient(townDefence, threat, safeAttackRatio))
				return true;
		}

		return false;
	}

	bool isDefenderReleaseAllowedForTownCapture(
		const CGHeroInstance & defender,
		const CGObjectInstance & target,
		bool targetIsEnemy,
		bool defenderMakesHomeStable,
		uint64_t remainingTownReinforcement,
		int dayOfWeek,
		int daysInWeek)
	{
		if(target.ID != Obj::TOWN || !targetIsEnemy)
			return false;

		if(!defenderMakesHomeStable)
			return dayOfWeek != daysInWeek || remainingTownReinforcement == 0;

		const uint64_t ignoredReinforcement = std::max<uint64_t>(1000, defender.getTotalStrength() / 20);
		if(remainingTownReinforcement > ignoredReinforcement)
			return false;

		return dayOfWeek != daysInWeek || remainingTownReinforcement == 0;
	}

	bool isSafeSameTurnReturnPath(const CGHeroInstance & hero, const AIPath & path, float safeAttackRatio, float availableMovement)
	{
		if(path.targetHero != &hero || path.heroArmy == nullptr)
			return false;

		if(path.turn() != 0 || path.exchangeCount != 1)
			return false;

		if(path.getFirstBlockedAction())
			return false;

		for(const auto & node : path.nodes)
		{
			if(node.targetHero != &hero || node.specialAction)
				return false;
		}

		if(!isSafeToVisit(&hero, path.heroArmy, path.getTotalDanger(), safeAttackRatio))
			return false;

		return path.movementCost() * 2.0f <= availableMovement;
	}

	bool isSafeSameTurnReturnPath(const CGHeroInstance & hero, const AIPath & path, float safeAttackRatio)
	{
		const float movementLimit = std::max(1, hero.movementPointsLimit());
		const float availableMovement = hero.movementPointsRemaining() / movementLimit;

		return isSafeSameTurnReturnPath(hero, path, safeAttackRatio, availableMovement);
	}

	void enqueueTownDefenceRecruitment(TGoalVec & tasks, const CGTownInstance & town, const Nullkiller & ai)
	{
		const uint64_t reinforcement = ai.armyManager->howManyReinforcementsCanBuy(town.getUpperArmy(), &town);
		if(reinforcement)
		{
#if NK2AI_TRACE_LEVEL >= 1
			logAi->trace("Town %s can buy defence army %lld", town.getNameTranslated(), reinforcement);
#endif

			// TODO: Mircea: This won't have any money left because BuyArmyBehavior runs first and could have used all resources by now
			tasks.push_back(Goals::sptr(Goals::BuyArmy(&town, reinforcement).setpriority(0.5f)));
		}
	}

}

}
