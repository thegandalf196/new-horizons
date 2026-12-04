/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

#include <cstdint>

class CGHeroInstance;
class CGObjectInstance;
class CGTownInstance;
class CGameState;
class IGameInfoCallback;
class PlayerState;
namespace newHorizonsEstates { struct KingdomState; }

namespace newHorizonsGovernors
{
inline constexpr uint32_t INTERREGNUM_DAYS = 7;

DLL_LINKAGE bool governorsModeEnabled(const IGameInfoCallback & callback);
DLL_LINKAGE uint32_t appointmentInterregnumDays(const IGameInfoCallback & callback);
DLL_LINKAGE uint32_t townAppointmentReadyDay(const CGTownInstance & town);
DLL_LINKAGE uint32_t heroAppointmentReadyDay(const CGHeroInstance & hero);
DLL_LINKAGE bool canAppointGovernor(const CGTownInstance & town, const CGHeroInstance & hero);
/// Checks the whole change before recording cooldowns or changing assignments.
DLL_LINKAGE bool validAppointmentTransition(const PlayerState & player,
	const newHorizonsEstates::KingdomState & next);
DLL_LINKAGE void recordEndedAppointment(CGameState & state, ObjectInstanceID town, ObjectInstanceID hero);
DLL_LINKAGE void recordRemovedGovernorObject(PlayerState & player, const CGObjectInstance & object);
DLL_LINKAGE void applyAppointmentInterregnums(PlayerState & player,
	const newHorizonsEstates::KingdomState & next);
/// Called before ownership cleanup, including a captured vacant office.
DLL_LINKAGE void recordGovernorTownCapture(CGameState & state, const CGTownInstance & town);
}
