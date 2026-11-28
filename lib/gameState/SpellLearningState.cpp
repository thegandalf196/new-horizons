/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "SpellLearningState.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "../CPlayerState.h"
#include "../entities/hero/NewHorizonsConfluxAdventureSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../networkPacks/PacksForClient.h"
#include "../GameLibrary.h"
#include "../spells/CSpellHandler.h"

void validateSpellLearningIds(const std::set<SpellID> & spells)
{
	for(const auto spell : spells)
		if(!spell.hasValue() || !LIBRARY->spellh->getByIndex(spell.getNum()))
			throw std::runtime_error("Spell learning references an invalid spell");
}

void applySpellLearning(CGameState & gs, ChangeSpells & pack)
{
	validateSpellLearningIds(pack.spells);
	CGHeroInstance *hero = gs.getHero(pack.hid);
	if(!hero)
	{
		if(!pack.spells.empty() || pack.learningGoldReward != 0)
			throw std::runtime_error("Spell learning references a missing hero");
		return;
	}
	const auto * owner = hero && hero->getOwner().isValidPlayer() ? gs.getPlayerState(hero->getOwner()) : nullptr;
	const auto expectedGold = pack.learn && owner
		? newHorizonsHeroes::wiseBenefactorReward(hero, pack.spells, owner->resources[EGameResID::GOLD]) : 0;
	if(pack.learningGoldReward != expectedGold)
		throw std::runtime_error("Wise Benefactor reward disagrees with newly learned spells");

	if(pack.learn)
		for(const auto & sid : pack.spells)
			hero->addSpellToSpellbook(sid);
	else
		for(const auto & sid : pack.spells)
			hero->removeSpellFromSpellbook(sid);
	if(expectedGold > 0)
	{
		SetResources grant;
		grant.mode = ChangeValueMode::RELATIVE;
		grant.player = hero->getOwner();
		grant.res[EGameResID::GOLD] = expectedGold;
		GameStatePackVisitor visitor(gs);
		grant.visit(visitor);
	}
}
