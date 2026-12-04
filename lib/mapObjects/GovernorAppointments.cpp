/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorAppointments.h"
#include "CGHeroInstance.h"
#include "CGTownInstance.h"
#include "EstatesStewardship.h"
#include "../CPlayerState.h"
#include "../IGameSettings.h"
#include "../json/JsonNode.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"

#include <limits>

namespace newHorizonsGovernors
{
namespace
{
uint32_t interregnumDeadline(const CGameState & state)
{
	const uint32_t days = appointmentInterregnumDays(state);
	return state.day > std::numeric_limits<uint32_t>::max() - days
		? std::numeric_limits<uint32_t>::max() : state.day + days;
}

template<typename Key>
uint32_t readyDay(const std::map<Key, uint32_t> & days, Key key)
{
	const auto entry = days.find(key);
	return entry == days.end() ? 0 : entry->second;
}
}

bool governorsModeEnabled(const IGameInfoCallback & callback)
{
	return callback.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS);
}

uint32_t appointmentInterregnumDays(const IGameInfoCallback & callback)
{
	const auto & configured = callback.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["interregnumDays"];
	return configured.isNull() ? INTERREGNUM_DAYS : static_cast<uint32_t>(configured.Integer());
}

uint32_t townAppointmentReadyDay(const CGTownInstance & town)
{
	return governorsModeEnabled(*town.cb)
		? readyDay(town.cb->gameState().governorInterregnum.townReadyDays, town.id) : 0;
}

uint32_t heroAppointmentReadyDay(const CGHeroInstance & hero)
{
	return governorsModeEnabled(*hero.cb)
		? readyDay(hero.cb->gameState().governorInterregnum.heroReadyDays, hero.getHeroTypeID()) : 0;
}

bool canAppointGovernor(const CGTownInstance & town, const CGHeroInstance & hero)
{
	if(!town.getOwner().isValidPlayer() || town.getOwner() != hero.getOwner()
		|| !newHorizonsEstates::eligibleSteward(&hero)
		|| (town.getVisitingHero() != &hero && town.getGarrisonHero() != &hero))
		return false;
	const auto * player = town.cb->getPlayerState(town.getOwner());
	if(!player || !vstd::contains(player->getHeroes(), &hero))
		return false;
	const auto existing = player->estates.stewards.find(town.id);
	if(existing != player->estates.stewards.end())
		return existing->second == hero.id;
	const auto day = town.cb->gameState().day;
	return day >= townAppointmentReadyDay(town) && day >= heroAppointmentReadyDay(hero)
		&& std::none_of(player->estates.stewards.begin(), player->estates.stewards.end(),
			[&hero](const auto & entry) { return entry.second == hero.id; });
}

bool validAppointmentTransition(const PlayerState & player, const newHorizonsEstates::KingdomState & next)
{
	if(!governorsModeEnabled(*player.cb))
		return true;
	for(const auto & [townId, heroId] : next.stewards)
	{
		const auto current = player.estates.stewards.find(townId);
		if(current != player.estates.stewards.end() && current->second == heroId)
			continue;
		const auto * town = player.cb->getTown(townId);
		const auto * hero = player.cb->getHero(heroId);
		if(!town || !hero || !canAppointGovernor(*town, *hero))
			return false;
	}
	return true;
}

void recordEndedAppointment(CGameState & state, ObjectInstanceID town, ObjectInstanceID hero)
{
	if(!governorsModeEnabled(state))
		return;
	const auto until = interregnumDeadline(state);
	if(until == 0)
		return;
	auto & townReady = state.governorInterregnum.townReadyDays[town];
	townReady = std::max(townReady, until);
	const auto * departing = hero == ObjectInstanceID::NONE ? nullptr : state.getHero(hero);
	if(departing)
	{
		auto & heroReady = state.governorInterregnum.heroReadyDays[departing->getHeroTypeID()];
		heroReady = std::max(heroReady, until);
	}
}

void recordRemovedGovernorObject(PlayerState & player, const CGObjectInstance & object)
{
	if(!governorsModeEnabled(*player.cb))
		return;
	for(const auto & [town, hero] : player.estates.stewards)
		if(town == object.id || hero == object.id)
			recordEndedAppointment(player.cb->gameState(), town, hero);
}

void applyAppointmentInterregnums(PlayerState & player, const newHorizonsEstates::KingdomState & next)
{
	if(!governorsModeEnabled(*player.cb))
		return;
	for(const auto & [town, hero] : player.estates.stewards)
	{
		const auto replacement = next.stewards.find(town);
		if(replacement == next.stewards.end() || replacement->second != hero)
			recordEndedAppointment(player.cb->gameState(), town, hero);
	}
}

void recordGovernorTownCapture(CGameState & state, const CGTownInstance & town)
{
	if(!governorsModeEnabled(state))
		return;
	const auto * governor = newHorizonsEstates::townSteward(town);
	recordEndedAppointment(state, town.id, governor ? governor->id : ObjectInstanceID::NONE);
}
}
