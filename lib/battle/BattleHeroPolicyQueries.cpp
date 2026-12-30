/*
 * BattleHeroPolicyQueries.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "AttackForecastScope.h"
#include "CBattleInfoEssentials.h"
#include "IBattleState.h"
#include "CPlayerBattleCallback.h"
#include "BattleInfo.h"
#include "Unit.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../mapObjects/CGHeroInstance.h"
#include <typeinfo>

namespace
{
thread_local int attackForecastDepth = 0;
}

AttackForecastScope::AttackForecastScope()
{
	++attackForecastDepth;
}

AttackForecastScope::~AttackForecastScope()
{
	--attackForecastDepth;
}

bool AttackForecastScope::active()
{
	return attackForecastDepth > 0;
}

bool CBattleInfoEssentials::battleDoWeKnowAbout(BattleSide side) const
{
	RETURN_IF_NOT_BATTLE(false);
	auto p = battleGetMySide();
	return p == BattleSide::ALL_KNOWING || p == side;
}

bool CBattleInfoEssentials::battleReadsHeroOf(BattleSide side) const
{
	return battleDoWeKnowAbout(side) || AttackForecastScope::active();
}

const CGHeroInstance * CBattleInfoEssentials::battleGetFightingHero(BattleSide side) const
{
	RETURN_IF_NOT_BATTLE(nullptr);
	if(side != BattleSide::DEFENDER && side != BattleSide::ATTACKER)
	{
		logGlobal->error("FIXME: %s wrong argument!", __FUNCTION__);
		return nullptr;
	}

	if(!battleReadsHeroOf(side))
	{
		// A player-scoped callback is expected to query hidden sides while
		// evaluating battle state. Keep the visibility check, but do not turn
		// every denied query into an error-level log entry.
		return nullptr;
	}

	return getBattle()->getSideHero(side);
}

VisibleHeroPolicy CBattleInfoEssentials::battleGetVisibleHeroPolicy(BattleSide side) const
{
	if(!getBattle() || (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER))
		return {side, VisibleHeroPolicy::Knowledge::UNAVAILABLE, nullptr};
	if(!battleReadsHeroOf(side))
	{
		// Native battle Hero presence is already public through battleHasHero.
		// Certify absence only in that exact source domain; a custom callback's
		// missing legacy address never proves that a hidden Hero is absent.
		if(typeid(*this) == typeid(CPlayerBattleCallback) && typeid(*getBattle()) == typeid(BattleInfo))
		{
			const auto observerSide = battleGetMySide();
			if((observerSide == BattleSide::ATTACKER || observerSide == BattleSide::DEFENDER) && !battleHasHero(side))
				return {side, VisibleHeroPolicy::Knowledge::KNOWN_ABSENT, nullptr};
		}
		return {side, VisibleHeroPolicy::Knowledge::HIDDEN_UNKNOWN, nullptr};
	}
	const auto * hero = getBattle()->getSideHero(side);
	return {side, hero ? VisibleHeroPolicy::Knowledge::VISIBLE_HERO
		: VisibleHeroPolicy::Knowledge::KNOWN_ABSENT, hero};
}

const CArtifact * CBattleInfoEssentials::battleGetDeployedMachineItem(const battle::Unit & unit) const
{
	RETURN_IF_NOT_BATTLE(nullptr);
	const auto side = unit.unitSide();
	const bool cart = unit.isAmmoCart();
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || (!cart && !unit.isFirstAidTent()))
		return nullptr;
	// Read past the visibility rule of battleGetFightingHero on purpose: only the item leaves this query.
	const auto * hero = getBattle()->getSideHero(side);
	const auto * item = hero ? hero->getArt(cart ? ArtifactPosition::MACH2 : ArtifactPosition::MACH3) : nullptr;
	return item ? item->getType() : nullptr;
}
