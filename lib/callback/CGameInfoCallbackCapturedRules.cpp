/*
 * CGameInfoCallbackCapturedRules.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CGameInfoCallback.h"

#include "../gameState/CGameState.h"

// Read-only forwards of the world's captured rule documents and match-wide
// policies. Each reads the live world on every call: no query cache, so the
// answer follows the world's lifetime and a loaded save's captured values.

const JsonNode & CGameInfoCallback::getMagicRules() const
{
	return gameState().getMagicRules();
}

std::shared_ptr<const nativeRules::CapturedRuleDocument> CGameInfoCallback::getCapturedMagicRules() const
{
	return gameState().getCapturedMagicRules();
}

const JsonNode & CGameInfoCallback::getHeroDevelopmentRules() const
{
	return gameState().getHeroDevelopmentRules();
}

bool CGameInfoCallback::isLeadershipBypassed() const
{
	return gameState().leadershipBypass;
}

LeadershipMode CGameInfoCallback::getLeadershipMode() const
{
	return gameState().leadershipMode;
}

bool CGameInfoCallback::isDaysMarchEnabled() const
{
	return gameState().daysMarchEnabled;
}

bool CGameInfoCallback::areCaravansEnabled() const
{
	return gameState().getCaravanSettings().enabled;
}

bool CGameInfoCallback::isFogOfWarEnabled() const
{
	return gameState().fogOfWarEnabled;
}

const tournament::Match * CGameInfoCallback::getTournament() const
{
	const auto & match = gameState().tournamentMatch;
	return match ? &*match : nullptr;
}

const JsonNode & CGameInfoCallback::getHeroCapabilityRules() const
{
	return gameState().getHeroCapabilityRules();
}

const JsonNode & CGameInfoCallback::getHeroMasteryRules() const
{
	return gameState().getHeroMasteryRules();
}

const nativeRules::CompiledCapabilityRules * CGameInfoCallback::getCompiledHeroCapabilityRules() const
{
	return gameState().getCompiledHeroCapabilityRules();
}

const JsonNode & CGameInfoCallback::getHeroPerkRules() const
{
	return gameState().getHeroPerkRules();
}

const newHorizonsCreatures::CreatureCategoryRules & CGameInfoCallback::getCreatureCategoryRules() const
{
	return gameState().getCreatureCategoryRules();
}

const std::set<ArtifactID> & CGameInfoCallback::getRandomArtifactPoolExclusions() const
{
	return gameState().getRandomArtifactPoolExclusions();
}
