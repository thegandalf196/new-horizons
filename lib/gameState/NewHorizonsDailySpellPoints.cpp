/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsDailySpellPoints.h"
#include "CGameState.h"
#include "../CPlayerState.h"
#include "../battle/BattleInfo.h"
#include "../battle/SideInBattle.h"
#include "../entities/hero/NewHorizonsHoardedPower.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/GovernorTerrainEconomy.h"
#include "../networkPacks/PacksForClient.h"
#include "../networkPacks/NetPackVisitor.h"
#include "../spells/NewHorizonsMagic.h"
#include <map>

namespace newHorizonsDailySpellPoints
{
namespace
{
bool capturedHoardedPower(const CGHeroInstance * hero)
{
	return hero && newHorizonsMagic::spellPointRulesActive(hero->getMagicRules())
		&& newHorizonsHeroes::hoardedPowerCap(*hero).has_value();
}
void refillCisternBuffer(CGHeroInstance & hero)
{
	if(!newHorizonsMagic::spellPointRulesActive(hero.getMagicRules()))
		return;
	int cap = newHorizonsGovernors::cisternBufferCapacity(hero);
	if(const auto personalCap = newHorizonsHeroes::hoardedPowerCap(hero))
		cap = std::min(cap, *personalCap);
	const int gain = cap - hero.getBufferSpellPoints();
	if(gain > 0)
		hero.grantBufferSpellPoints(gain);
}

SideInBattle * battleSide(CGameState & state, ObjectInstanceID id)
{
	for(auto & battle : state.currentBattles)
		if(battle)
			for(const auto sideID : {BattleSide::ATTACKER, BattleSide::DEFENDER})
				if(auto & side = battle->getSide(sideID); side.heroID == id)
					return &side;
	return nullptr;
}
}
void apply(CGameState & state, NewTurn & pack, ICPackVisitor & visitor)
{
	// NewTurn has always applied pooled regeneration implicitly. Owned Nagash
	// also needs the post-expiry graph, even when a pre-expiry quote was zero.
	const bool completedDay = pack.day > 1;
	const bool refillCisterns = completedDay && newHorizonsGovernors::terrainProvisioningEnabled(state);
	std::map<ObjectInstanceID, CGHeroInstance *> owned;
	for(auto & [color, player] : state.players)
		for(auto * hero : player.getHeroes())
			if(hero && (refillCisterns || capturedHoardedPower(hero)) && hero->getOwner() == color
				&& state.getHero(hero->id) == hero)
				owned.emplace(hero->id, hero);
	for(auto & mana : pack.heroesMana)
	{
		// Older NewTurn payloads may contain both Normal and Buffer quotes.
		// Suppress all such Nagash entries, including duplicates and unowned
		// recipients; authoritative owned/tavern membership decides recovery.
		if(!capturedHoardedPower(state.getHero(mana.hid)))
			mana.visit(visitor);
	}
	for(const auto & [id, hero] : owned)
	{
		auto * side = battleSide(state, id);
		if(capturedHoardedPower(hero))
			newHorizonsHeroes::applyDailyHoardedPower(*hero, completedDay, side);
		if(refillCisterns && !side)
			refillCisternBuffer(*hero);
	}
}
}
