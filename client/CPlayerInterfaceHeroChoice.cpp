/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CPlayerInterface.h"
#include "GameEngine.h"
#include "GameInstance.h"
#include "adventureMap/AdventureMapInterface.h"
#include "battle/BattleInterface.h"
#include "gui/WindowHandler.h"
#include "HeroMovementController.h"
#include "mapView/mapHandler.h"
#include "windows/CHeroWindow.h"
#include "windows/CKingdomInterface.h"
#include "windows/HeroChoiceWindow.h"
#include "../lib/ConditionalWait.h"
#include "../lib/callback/CCallback.h"
#include "../lib/callback/HeroChoicePresentation.h"
#include "../lib/mapObjects/CGHeroInstance.h"

// The choices of gained levels are stored on the hero. This file decides when their windows
// open and close; the windows themselves are queued like every other dialog of the player.

void CPlayerInterface::heroChoicePending(const CGHeroInstance * hero)
{
	// The window waits for a quiet moment: see showNewHeroChoice.
	heroChoicesChanged(hero);
}

void CPlayerInterface::heroChoicesChanged(const CGHeroInstance * hero)
{
	if(hero->getOwner() != playerID)
		return;
	if(const auto & current = hero->getChoices().current; current && current->answer)
		withdrawHeroChoice(current->id); // Accepted during a battle; nothing is left to ask.
	if(adventureInt)
		adventureInt->onHeroChanged(hero);
	commandProgressionChanged(hero->id);
}

bool CPlayerInterface::canShowHeroChoice() const
{
	return GAME->interface() == this && !battleInt && !isAutoFightOn && dialogs.empty() && !showingDialog->isBusy()
		&& !delayQueuedDialogsUntilInputSettles && !levelUpChainPendingContinuation
		&& !movementController->isHeroMoving() && !GAME->map().hasOngoingAnimations();
}

void CPlayerInterface::showNewHeroChoice()
{
	if(!makingTurn || !canShowHeroChoice())
		return;
	const auto offer = [this](const CGHeroInstance * hero)
	{
		if(!canAnswerHeroChoice(*hero) || hero->getChoices().current->postponed)
			return false;
		presentHeroChoice(*this, *hero);
		return true;
	};
	// After an answer given in the hero window, the same hero's next choice follows there.
	if(const auto window = ENGINE->windows().topWindow<CHeroWindow>())
	{
		if(window->curHero->getOwner() == playerID)
			offer(window->curHero);
		return;
	}
	if(!ENGINE->windows().topWindow<AdventureMapInterface>())
		return;
	for(const auto * hero : cb->getHeroesInfo())
		if(hero->getOwner() == playerID && offer(hero))
			return;
}

bool CPlayerInterface::openHeroChoice(const CGHeroInstance * hero)
{
	if(hero->getOwner() != playerID || !canShowHeroChoice() || !canAnswerHeroChoice(*hero))
		return false;
	presentHeroChoice(*this, *hero);
	return true;
}

void CPlayerInterface::postponeHeroChoice(QueryID id)
{
	for(const auto * hero : cb->getHeroesInfo())
		if(hero->getOwner() == playerID && hero->getChoices().isCurrent(id) && !hero->getChoices().current->postponed)
			cb->postponeHeroChoice(hero->id, id);
	withdrawHeroChoice(id);
}

void CPlayerInterface::withdrawHeroChoice(QueryID id)
{
	const auto dialog = findPendingDialog(id);
	if(!id.hasValue() || dialog == dialogs.end())
		return;
	if(dialog->state == PendingDialog::State::AwaitingQueryResolution)
		showingDialog->setFree();
	dialogs.erase(dialog);
	closeWithdrawnHeroChoice();
}

void CPlayerInterface::withdrawHeroChoices()
{
	for(const auto & window : ENGINE->windows().findWindows<IHeroChoiceWindow>())
		withdrawHeroChoice(window->choiceID());
}

void CPlayerInterface::closeWithdrawnHeroChoice()
{
	// A help popup can cover the window; the frame update repeats this when it is gone.
	const auto window = ENGINE->windows().topWindow<IHeroChoiceWindow>();
	if(window && window->choiceID().hasValue() && findPendingDialog(window->choiceID()) == dialogs.end())
		window->withdraw();
}
