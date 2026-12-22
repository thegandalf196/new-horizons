/*
 * HeroProgressionNetPacks.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "Client.h"
#include "ClientNetPackVisitors.h"
#include "GameEngine.h"
#include "gui/WindowHandler.h"
#include "windows/HeroGrowthWindow.h"
#include "../lib/callback/CGameInterface.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGHeroInstance.h"

namespace
{
void notifyCommandProgression(CClient & client, ObjectInstanceID hero)
{
	// Copy: callbacks can change the installed interfaces while notifying them.
	// This is the after-state visitor; presentation reads the accepted receipt.
	const auto interfaces = client.playerint;
	for(const auto & entry : interfaces)
	{
		entry.second->invalidatePaths();
		entry.second->commandProgressionChanged(hero);
	}
}

void notifyHeroChoice(CClient & client, ObjectInstanceID id, bool ask)
{
	const auto * hero = client.gameInfo().getHero(id);
	const auto receiver = hero ? client.playerint.find(hero->getOwner()) : client.playerint.end();
	if(receiver == client.playerint.end())
		return;
	if(ask)
		receiver->second->heroChoicePending(hero);
	else
		receiver->second->heroChoicesChanged(hero);
}
}

void ApplyClientNetPackVisitor::visitHeroLevelGained(HeroLevelGained & pack)
{
	notifyHeroChoice(cl, pack.hero, false);
}

void ApplyClientNetPackVisitor::visitHeroChoiceUpdate(HeroChoiceUpdate & pack)
{
	if(pack.action == HeroChoiceUpdate::Action::POSTPONED)
		return; // Nothing on the screen depends on it.
	notifyHeroChoice(cl, pack.hero, pack.action == HeroChoiceUpdate::Action::RENUMBERED
		|| pack.action == HeroChoiceUpdate::Action::ANSWERED);
}

void ApplyClientNetPackVisitor::visitHeroPerkChosen(HeroPerkChosen & pack)
{
	notifyCommandProgression(cl, pack.hero);
}

void ApplyClientNetPackVisitor::visitHeroCommandProgression(HeroCommandProgression & pack)
{
	notifyCommandProgression(cl, pack.hero);
}

void ApplyClientNetPackVisitor::visitHeroCommandEnhancementDialog(HeroCommandEnhancementDialog & pack)
{
	notifyHeroChoice(cl, pack.offer.hero, true);
}

void ApplyClientNetPackVisitor::visitHeroCommandEnhancementChosen(HeroCommandEnhancementChosen & pack)
{
	// Accepted state is applied before this notification and before QueryResolved.
	// Neither this packet nor its request ACK completes the mandatory dialog.
	notifyCommandProgression(cl, pack.offer.hero);
}

void ApplyClientNetPackVisitor::visitHeroMasteryOffer(HeroMasteryOffer & pack)
{
	if(const auto * hero = cl.gameInfo().getHero(pack.offer.hero))
		for(const auto & window : ENGINE->windows().findWindows<HeroGrowthWindow>())
			window->refresh(*hero);
}

void ApplyClientNetPackVisitor::visitHeroMasteryDialog(HeroMasteryDialog & pack)
{
	notifyHeroChoice(cl, pack.offer.hero, true);
}

void ApplyClientNetPackVisitor::visitHeroMasteryChosen(HeroMasteryChosen & pack)
{
	// State is already applied; only QueryResolved completes the mandatory dialog.
	if(const auto * hero = cl.gameInfo().getHero(pack.hero))
		for(const auto & window : ENGINE->windows().findWindows<HeroGrowthWindow>())
			window->refresh(*hero);
}
