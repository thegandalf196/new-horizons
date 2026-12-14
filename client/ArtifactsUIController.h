/*
 * ArtifactsUIController.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../lib/constants/EntityIdentifiers.h"
#include "../lib/networkPacks/ArtifactLocation.h"

#include <memory>
#include <set>

class CGHeroInstance;
class DialogGateWorker;

class ArtifactsUIController
{
	size_t numOfMovedArts;
	size_t numOfArtsAskAssembleSession;
	std::shared_ptr<std::set<ArtifactID>> ignoredArtifacts = std::make_shared<std::set<ArtifactID>>();
	std::unique_ptr<DialogGateWorker> assemblyPrompts;

public:
	ArtifactsUIController();
	~ArtifactsUIController();

	/// Only the worker currently executing an assembly prompt has access to its wait.
	DialogGateWorker * currentAssemblyWorker() const;
	bool askToAssemble(const ArtifactLocation & al, const bool onlyEquipped = false, const bool checkIgnored = false);
	bool askToAssemble(const CGHeroInstance * hero, const ArtifactPosition & slot, const bool onlyEquipped = false,
		const bool checkIgnored = false);
	bool askToDisassemble(const CGHeroInstance * hero, const ArtifactPosition & slot);

	void artifactRemoved();
	void artifactMoved();
	void bulkArtMovementStart(size_t totalNumOfArts, size_t possibleAssemblyNumOfArts);
	void artifactAssembled();
	void artifactDisassembled();
};
