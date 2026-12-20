/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "CWindowObject.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/mapObjects/GovernorResearchState.h"
#include "../../lib/mapObjects/GovernorProjectState.h"
#include "../../lib/ResourceSet.h"

#include <optional>

class CButton;
class CListBox;
class CGTownInstance;

class CGovernorResearchWindow final : public CWindowObject
{
	struct Presentation
	{
		newHorizonsGovernors::ResearchState research;
		newHorizonsGovernors::ProjectState project;
		int64_t workRate;
		ResourceSet resources;
		PlayerColor owner;
		ObjectInstanceID governor;
		bool serving;
		bool activeTurn;
		int guildLevel;
		int borderRadius;
		bool operator==(const Presentation &) const = default;
	};

	ObjectInstanceID townId;
	std::optional<Presentation> lastPresentation;
	std::vector<SpellID> completedSpells;
	std::vector<std::shared_ptr<CIntObject>> elements;
	std::shared_ptr<CListBox> completedList;
	std::shared_ptr<CButton> commissionButton;
	std::shared_ptr<CButton> closeButton;

	std::shared_ptr<CIntObject> createSpellRow(size_t index);
	void chooseCommission();
	void showProject(const CGTownInstance & town);
	Presentation presentation(const CGTownInstance & town) const;
	void refreshIfChanged();

public:
	explicit CGovernorResearchWindow(ObjectInstanceID town);
	void updateResearch(ObjectInstanceID town);
	void show(Canvas & to) override;
	void showAll(Canvas & to) override;
};
