/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "NetPacksBase.h"
#include "../ResourceSet.h"
#include "../caravan/Caravan.h"
#include <optional>

struct DLL_LINKAGE CaravanCommand : CPackForServer
{
	caravans::Action action = caravans::Action::Recruit;
	ObjectInstanceID origin = ObjectInstanceID::NONE;
	ObjectInstanceID destination = ObjectInstanceID::NONE;
	uint32_t id = 0;
	uint32_t expectedNextId = 0;
	std::optional<caravans::Journey> expectedJourney;
	std::vector<caravans::DwellingOrder> purchases;
	std::vector<caravans::TownOrder> transfers;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_CARAVANS))
			throw std::runtime_error("Caravan commands require the caravan format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS)
			&& expectedJourney && expectedJourney->requiresGovernorFormat())
			throw std::runtime_error("Governor Caravan commands require the five-rank project format");
		h & static_cast<CPackForServer &>(*this);
		h & action & origin & destination & id & expectedNextId & expectedJourney & purchases & transfers;
	}
};

/// One authoritative inventory and journey transaction for the game state and its replicas.
struct DLL_LINKAGE CaravanUpdate : CPackForClient
{
	caravans::Update type = caravans::Update::Move;
	std::vector<caravans::Journey> journeys;
	std::vector<caravans::Journey> previousJourneys;
	std::vector<caravans::DwellingOrder> purchases;
	std::vector<caravans::TownOrder> transfers;
	ResourceSet cost;
	std::vector<SlotID> deliverySlots;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		if(!h.hasFeature(Handler::Version::NEW_HORIZONS_CARAVANS))
			throw std::runtime_error("Caravan updates require the caravan format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS))
		{
			const auto needsGovernor = [](const caravans::Journey & journey) { return journey.requiresGovernorFormat(); };
			if(std::ranges::any_of(journeys, needsGovernor) || std::ranges::any_of(previousJourneys, needsGovernor))
				throw std::runtime_error("Governor Caravan updates require the five-rank project format");
		}
		h & type & journeys & previousJourneys & purchases & transfers & cost & deliverySlots;
	}
};
