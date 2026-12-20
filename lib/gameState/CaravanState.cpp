/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"

#include "../CPlayerState.h"
#include "../StartInfo.h"
#include "../caravan/GovernorCaravanProjects.h"
#include "../mapObjects/CGTownInstance.h"

void CGameState::initCaravans()
{
	caravanSettings = caravans::captureSettings(getSettings());
	// The NH Options request is admitted once per fresh world or chapter; loading never re-reads it.
	if(!scenarioOps->extraOptionsInfo.requestedCaravans())
		caravanSettings.enabled = false;
	logGlobal->info("Caravans: %s", caravanSettings.enabled ? "on" : "off");
	caravans.clear();
	caravanGovernorDispatches.clear();
	nextCaravanId = 1;
}

void CGameState::validateCaravanSerialization(bool supported, bool governorSupported) const
{
	if(!governorSupported && (!caravanGovernorDispatches.empty()
		|| std::ranges::any_of(caravans, [](const auto & entry)
		{
			const auto & journey = entry.second;
			return journey.hasGovernorSupport() || journey.governorSupportWeek != -1 || journey.governorGateRelay;
		})))
		throw std::runtime_error("Cannot discard Governor Caravan support in an older world format");
	auto historical = caravans::Settings{};
	historical.enabled = false;
	if(!supported && (!caravans.empty() || nextCaravanId != 1 || caravanSettings != historical))
		throw std::runtime_error("Cannot discard caravan state in an older world format");
}

void CGameState::validateCaravanState() const
{
	caravans::validateGovernorDispatchState(*this);
	if(nextCaravanId == 0 || caravanSettings.dailyMovement <= 0
		|| (!caravanSettings.enabled && (!caravans.empty() || nextCaravanId != 1)))
		throw std::runtime_error("Invalid caravan settings or identifier counter");
	for(const auto & [id, caravan] : caravans)
	{
		if(id == 0 || id >= nextCaravanId || id != caravan.id || !players.contains(caravan.owner)
			|| caravan.origin == ObjectInstanceID::NONE || caravan.destination == ObjectInstanceID::NONE
			|| !caravan.destinationOwner.isValidPlayer() || !isInTheMap(caravan.position)
			|| caravan.status > caravans::Status::AwaitingGarrisonSpace || caravan.remainingDays < -1
			|| caravan.cargo.empty() || caravan.revision == 0
			|| caravan.revision == std::numeric_limits<uint64_t>::max() || !caravans::validGovernorJourney(caravan))
			throw std::runtime_error("Invalid saved caravan journey");
		for(const auto & stack : caravan.cargo)
			if(!stack || !stack->getType() || stack->getCount() <= 0 || stack->getArmy())
				throw std::runtime_error("Invalid saved caravan cargo");
	}
}

void CGameState::suspendCaravansTo(ObjectInstanceID town)
{
	for(auto & [id, caravan] : caravans)
		if(caravan.destination == town)
		{
			// Exhausted journeys are terminal. Capture must still suspend them without
			// throwing after the owning town has changed hands. Commands refuse them.
			if(caravan.revision < std::numeric_limits<uint64_t>::max() - 1)
				++caravan.revision;
			caravan.status = caravans::Status::AwaitingRedirection;
			caravan.remainingDays = -1;
		}
}
