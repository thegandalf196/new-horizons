/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#pragma once

#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/ResourceSet.h"
class CCallback;

namespace NK2AI
{
class Nullkiller;

/// Treasury remaining after normal spending commitments and emergency reserves.
ResourceSet spareAdministrationBudget(const Nullkiller & ai);

/// Fill vacant appointments, respecting local residence in the governor profile.
void appointAvailableStewards(CCallback & callback, PlayerColor owner);

/// Town decisions taken before turn planning, so the planner sees their effect: stewards
/// when neither Governors nor projects are enabled, and Elemental Nexus growth modes.
void administerTownsBeforePlanning(CCallback & callback, PlayerColor owner);

/// Use spare resources for learnable combat spells after ordinary turn spending.
void commissionAffordableGovernorResearch(CCallback & callback, const Nullkiller & ai);
}
