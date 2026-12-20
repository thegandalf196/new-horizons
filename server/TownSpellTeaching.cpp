/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/NewHorizonsSage.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/spells/CSpell.h"
#include "../lib/spells/NewHorizonsMagic.h"

void CGameHandler::giveSpells(const CGTownInstance *t, const CGHeroInstance *h, bool includeAdventureSpells)
{
	const bool firstGuildVisit = h->getVisitedTown() == t && newHorizonsSage::firstGuildVisit(*h, *t);
	const bool learnSageSpell = firstGuildVisit && newHorizonsSage::learningSelected(*h);
	if(firstGuildVisit && newHorizonsSage::hasVisitReward(*h, *t))
	{
		SetNewHorizonsSageGuildVisit receipt;
		receipt.hero = h->id;
		receipt.town = t->id;
		receipt.revealedSpell = newHorizonsSage::wisdomReveal(*h, *t).value_or(SpellID::NONE);
		sendAndApply(receipt);
	}
	if (!h->hasSpellbook())
		return; //hero hasn't spellbook
	const auto & magicRules = gameInfo().getMagicRules();
	ChangeSpells cs;
	cs.hid = h->id;
	cs.learn = true;
	if (t->hasBuilt(BuildingSubID::AURORA_BOREALIS) && t->hasBuilt(BuildingID::MAGES_GUILD_1))
	{
		// Aurora Borealis give spells of all levels even if only level 1 mages guild built
		for (int i = 0; i < GameConstants::SPELL_LEVELS; i++)
		{
			std::vector<SpellID> spells;
			gameState().getAllowedSpells(spells, i+1);
			for (const auto & spell : spells)
				if(!newHorizonsMagic::isAdventureSpell(magicRules, spell) && h->canLearnSpell(spell.toSpell()))
					cs.spells.insert(spell);
		}
	}
	else
	{
		for (int i = 0; i < t->mageGuildLevel(); i++)
		{
			for (int j = 0; j < t->spellsAtLevel(i+1, true) && j < t->spells.at(i).size(); j++)
			{
				const auto spellID = t->spells.at(i).at(j);
				if(!newHorizonsMagic::isAdventureSpell(magicRules, spellID) && h->canLearnSpell(spellID.toSpell()))
					cs.spells.insert(spellID);
			}
		}
	}
	if(includeAdventureSpells && newHorizonsMagic::adventureSpellRulesActive(gameInfo().getMagicRules()))
	{
		for(int guildLevel = 1; guildLevel <= 5; ++guildLevel)
		{
			if(!t->hasNewHorizonsAdventureSpellUnlocked(guildLevel))
				continue;

			const auto spellID = newHorizonsMagic::adventureSpellForGuildLevel(magicRules, guildLevel);
			const auto * spell = spellID.toSpell();
			if(spell && gameInfo().isAllowed(spellID) && h->canLearnAdventureSpellFromGuild(spell, t))
				cs.spells.insert(spellID);
		}
	}
	if (!cs.spells.empty())
		sendAndApply(cs);
	giveGovernorResearchSpells(t, h);
	if(learnSageSpell)
		if(const auto spell = newHorizonsSage::selectSpell(*h, *t))
			changeSpells(h, true, {*spell});
}
