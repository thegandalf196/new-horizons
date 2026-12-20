/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Caravan.h"

#include "../gameState/CGameState.h"
#include "../IGameSettings.h"
#include "../mapObjects/CGDwelling.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"

namespace caravans
{
Caravan::Caravan() = default;
Caravan::~Caravan() = default;
Caravan::Caravan(Caravan &&) noexcept = default;
Caravan & Caravan::operator=(Caravan &&) noexcept = default;

Settings captureSettings(const IGameSettings & settings)
{
	const auto & value = settings.getValue(EGameSettings::CARAVANS_RULES);
	if(!value.isNull() && !value.isStruct())
		throw std::runtime_error("Caravan rules must be an object");
	const auto & enabled = value["enabled"];
	const auto & movement = value["dailyMovement"];
	Settings result;
	if(!enabled.isNull())
	{
		if(!enabled.isBool())
			throw std::runtime_error("Caravan enabled setting must be boolean");
		result.enabled = enabled.Bool();
	}
	if(!movement.isNull())
	{
		if(!movement.isNumber())
			throw std::runtime_error("Caravan daily movement must be a positive 32-bit integer");
		const auto points = movement.Float();
		if(!(points >= 1 && points <= std::numeric_limits<int32_t>::max()) || std::floor(points) != points)
			throw std::runtime_error("Caravan daily movement must be a positive 32-bit integer");
		result.dailyMovement = static_cast<int32_t>(points);
	}
	return result;
}

bool isFriendlyTown(const CGameState & gs, PlayerColor owner, const CGTownInstance * town)
{
	return town && town->getOwner().isValidPlayer()
		&& gs.getPlayerRelations(owner, town->getOwner()) != PlayerRelations::ENEMIES;
}

bool isTownGarrisonAvailable(const CGTownInstance & town)
{
	const auto * garrison = town.getGarrisonHero();
	const auto * visitor = town.getVisitingHero();
	return !town.battle && !(garrison && garrison->battle) && !(visitor && visitor->battle);
}

bool isExternalDwelling(const CGDwelling * dwelling)
{
	return dwelling && (dwelling->ID == Obj::CREATURE_GENERATOR1 || dwelling->ID == Obj::CREATURE_GENERATOR4);
}
}
