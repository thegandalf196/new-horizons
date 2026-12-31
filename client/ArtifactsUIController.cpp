/*
 * ArtifactsUIController.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
 
#include "StdInc.h"
#include "ArtifactsUIController.h"
#include "CPlayerInterface.h"
#include "DialogGateWait.h"

#include "GameEngine.h"
#include "GameInstance.h"
#include "gui/WindowHandler.h"
#include "widgets/CComponent.h"
#include "windows/CWindowWithArtifacts.h"
#include "windows/InfoWindows.h"

#include "../lib/ConditionalWait.h"
#include "../lib/GameLibrary.h"
#include "../lib/callback/CCallback.h"
#include "../lib/entities/artifact/ArtifactPopupText.h"
#include "../lib/entities/artifact/ArtifactUtils.h"
#include "../lib/entities/artifact/CArtifact.h"
#include "../lib/entities/hero/HomelandRegalia.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/texts/CGeneralTextHandler.h"
#include "../lib/texts/MetaString.h"

#include <exception>
#include <optional>
#include <utility>
#include <vector>

ArtifactsUIController::ArtifactsUIController()
{
	numOfMovedArts = 0;
	numOfArtsAskAssembleSession = 0;
}

ArtifactsUIController::~ArtifactsUIController() = default;

DialogGateWorker * ArtifactsUIController::currentAssemblyWorker() const
{
	return assemblyPrompts && assemblyPrompts->isCurrentThread() ? assemblyPrompts.get() : nullptr;
}

bool ArtifactsUIController::askToAssemble(const ArtifactLocation & al, const bool onlyEquipped, const bool checkIgnored)
{
	if(auto hero = GAME->interface()->cb->getHero(al.artHolder))
	{
		if(hero->getArt(al.slot) == nullptr)
		{
			logGlobal->error("artifact location %d points to nothing", al.slot.num);
			return false;
		}
		return askToAssemble(hero, al.slot, onlyEquipped, checkIgnored);
	}
	return false;
}

namespace
{
struct AssemblyOption
{
	ArtifactID id;
	MetaString question;
};

/// What the item does, and what the Homeland Regalia does for this hero.
MetaString itemText(const CArtifact & item, const CGHeroInstance & hero)
{
	MetaString message = MetaString::createFromRawString(artifactPopupText::describe(item));
	const auto regalia = item.hasBonusOfType(BonusType::HOMELAND_REGALIA) ? homelandRegalia::effectTextID(hero) : std::string();
	if(!regalia.empty())
	{
		message.appendEOL();
		message.appendEOL();
		message.appendTextID(regalia);
	}
	return message;
}

MetaString assemblyQuestion(const CArtifact & combinedArt, const CGHeroInstance & hero)
{
	MetaString message = itemText(combinedArt, hero);
	message.appendEOL();
	message.appendEOL();
	if(combinedArt.isFused())
		message.appendTextID("vcmi.heroWindow.fusingArtifact.fusing");
	else
		message.appendTextID("core.genrltxt.732"); // You possess all of the components needed to assemble the
	message.replaceName(combinedArt.getId());
	return message;
}

void askAssemblyQuestions(CPlayerInterface & owner, DialogGateWorker & worker, ObjectInstanceID hero, ArtifactPosition slot,
	const std::vector<AssemblyOption> & options, const std::shared_ptr<std::set<ArtifactID>> & ignored)
{
	for(const auto & option : options)
	{
		if(ignored && !ignored->insert(option.id).second)
			continue;

		// A level-up that is shown or queued must be answered first.
		if(!CPlayerInterface::waitWhileAnyDialog(&owner))
			return;
		const auto answer = std::make_shared<std::optional<bool>>();
		owner.showYesNoDialog(option.question.toString(&GAME->translator()), [answer] { *answer = true; },
			[answer] { *answer = false; }, {std::make_shared<CComponent>(ComponentType::ARTIFACT, option.id)});

		const std::weak_ptr<CInfoWindow> prompt = ENGINE->windows().topWindow<CInfoWindow>();
		const auto confirmed = worker.waitForAnswer(*answer, [&]
		{
			if(!GAME || GAME->interface() != &owner)
				return false;
			const auto window = prompt.lock();
			return window && (ENGINE->windows().isTopWindow(window)
				|| vstd::contains(ENGINE->windows().findWindows<CInfoWindow>(), window));
		});

		// A level-up can also arrive while the prompt is open.
		if(!confirmed.has_value() || !CPlayerInterface::waitWhileAnyDialog(&owner))
			return;
		if(*confirmed)
		{
			owner.cb->assembleArtifacts(hero, slot, true, option.id);
			return;
		}
	}
}
}

bool ArtifactsUIController::askToAssemble(const CGHeroInstance * hero, const ArtifactPosition & slot,
	const bool onlyEquipped, const bool checkIgnored)
{
	assert(hero);
	const auto art = hero->getArt(slot);
	assert(art);

	auto * const owner = GAME->interface();
	if(ENGINE->isRoeData() || !owner || owner->artifactController.get() != this || hero->tempOwner != owner->playerID)
		return false;

	if(numOfArtsAskAssembleSession != 0)
		numOfArtsAskAssembleSession--;

	std::vector<AssemblyOption> options;
	for(const auto * combinedArt : ArtifactUtils::assemblyPossibilities(hero, art->getTypeId(), onlyEquipped))
		options.push_back({combinedArt->getId(), assemblyQuestion(*combinedArt, *hero)});
	if(options.empty())
		return false;

	if(!assemblyPrompts)
		assemblyPrompts = std::make_unique<DialogGateWorker>();

	// Capture values and this bulk transfer's ignore set, never a hero or a window.
	return assemblyPrompts->enqueue(ENGINE->interfaceMutex, owner->showingDialog->terminationToken(),
		[heroID = hero->id, slot, options = std::move(options), ignored = checkIgnored ? ignoredArtifacts : nullptr]
		{
			auto * const current = GAME ? GAME->interface() : nullptr;
			auto * const worker = current ? current->artifactController->currentAssemblyWorker() : nullptr;
			if(!worker)
				return;
			try
			{
				askAssemblyQuestions(*current, *worker, heroID, slot, options, ignored);
			}
			catch(const std::exception & error)
			{
				logGlobal->error("Artifact assembly prompt failed: %s", error.what());
				ENGINE->requestGuiTaskFailureShutdown();
			}
		});
}

bool ArtifactsUIController::askToDisassemble(const CGHeroInstance * hero, const ArtifactPosition & slot)
{
	assert(hero);
	const auto art = hero->getArt(slot);
	assert(art);

	if(ENGINE->isRoeData())
		return false;

	if(hero->tempOwner != GAME->interface()->playerID)
		return false;

	if(art->hasParts())
	{
		if(ArtifactUtils::isSlotBackpack(slot) && !ArtifactUtils::isBackpackFreeSlots(hero, art->getType()->getConstituents().size() - 1))
			return false;

		MetaString message = itemText(*art->getType(), *hero);
		message.appendEOL();
		message.appendEOL();
		message.appendTextID("core.genrltxt.733"); // Do you wish to disassemble this artifact?
		GAME->interface()->showYesNoDialog(message.toString(&GAME->translator()), [hero, slot]()
			{
				GAME->interface()->cb->assembleArtifacts(hero->id, slot, false, ArtifactID());
			}, nullptr);
		return true;
	}
	return false;
}

void ArtifactsUIController::artifactRemoved()
{
	for(const auto & artWin : ENGINE->windows().findWindows<IArtifactsHolder>())
		artWin->updateArtifacts();
	GAME->interface()->waitWhileDialog();
}

void ArtifactsUIController::artifactMoved()
{
	// If a bulk transfer has arrived, then redrawing only the last art movement.
	if(numOfMovedArts != 0)
		numOfMovedArts--;

	if(numOfMovedArts == 0)
	{
		for(const auto & artWin : ENGINE->windows().findWindows<IArtifactsHolder>())
			artWin->updateArtifacts();
	}
	GAME->interface()->waitWhileDialog();
}

void ArtifactsUIController::bulkArtMovementStart(size_t totalNumOfArts, size_t possibleAssemblyNumOfArts)
{
	assert(totalNumOfArts >= possibleAssemblyNumOfArts);
	numOfMovedArts = totalNumOfArts;
	if(numOfArtsAskAssembleSession == 0)
	{
		// Do not start the next session until the previous one is finished
		numOfArtsAskAssembleSession = possibleAssemblyNumOfArts;
		ignoredArtifacts = std::make_shared<std::set<ArtifactID>>();
	}
}

void ArtifactsUIController::artifactAssembled()
{
	for(const auto & artWin : ENGINE->windows().findWindows<IArtifactsHolder>())
		artWin->updateArtifacts();
}

void ArtifactsUIController::artifactDisassembled()
{
	for(const auto & artWin : ENGINE->windows().findWindows<IArtifactsHolder>())
		artWin->updateArtifacts();
}
