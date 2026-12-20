/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "CMap.h"
#include "../CPlayerState.h"
#include "../GameLibrary.h"
#include "../GameSettings.h"
#include "../IGameSettings.h"
#include "../gameState/CGameState.h"
#include "../json/JsonNode.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/GovernorResearch.h"
#include "../networkPacks/PacksForLobby.h"
#include "../spells/CSpellHandler.h"
#include "../spells/NewHorizonsMagic.h"

namespace
{
void validateResearchSpell(SpellID id)
{
	if(!id.hasValue() || static_cast<size_t>(id.getNum()) >= LIBRARY->spellh->objects.size())
		throw std::runtime_error("Governor research references an unknown spell");
	const auto * spell = LIBRARY->spellh->objects.at(id.getNum()).get();
	if(!spell || !spell->isCommonHeroSpell() || spell->isAdventure())
		throw std::runtime_error("Governor research requires an ordinary combat hero spell");
}

void validateTownResearch(const CGTownInstance & town, const JsonNode * capturedMagic)
{
	const auto & research = town.governorResearch;
	for(const auto spell : research.completed)
		validateResearchSpell(spell);
	if(research.activeSpell == SpellID::NONE)
		return;
	validateResearchSpell(research.activeSpell);
	if(!town.getOwner().isValidPlayer())
		throw std::runtime_error("An active Governor research commission requires an owned town");
	// A map is decoded before the world's captured magic and callback links.
	// Enforce the absolute bound there, then use the captured level at world admission.
	const int level = capturedMagic
		? newHorizonsMagic::spellLevel(*capturedMagic, research.activeSpell)
		: GameConstants::SPELL_LEVELS;
	if(research.daysCompleted >= newHorizonsGovernors::quote(level).days)
		throw std::runtime_error("Governor research progress exceeds the active commission duration");
}
}

void CMap::validateGovernorResearchSerialization(bool supported, const JsonNode * capturedMagic) const
{
	const auto & setting = getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC);
	if(!setting.isNull() && !setting.isBool())
		throw std::runtime_error("Governor research mode must be a boolean");
	const bool fullGovernors = getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS);
	const bool enabled = (setting.isBool() && setting.Bool()) || fullGovernors;
	if(enabled && !supported)
		throw std::runtime_error("Governor research mode requires the research save format");
	for(const auto & object : objects)
	{
		const auto * town = dynamic_cast<const CGTownInstance *>(object.get());
		if(!town)
			continue;
		town->governorResearch.validateSerialization(supported);
		if(!enabled && !town->governorResearch.empty())
			throw std::runtime_error("Governor research state requires enabled research mode");
		validateTownResearch(*town, capturedMagic);
	}
}

void CMap::validateTownDevelopmentSerialization(bool supported, bool nameModeSupported) const
{
	if(!supported)
		gameSettings->validateLegacyTownDevelopmentSerialization();
	newHorizonsTowns::validateMapSpecializations(*this, supported, nameModeSupported);
}

void CGameState::validateTownDevelopmentSerialization(bool supported, bool nameModeSupported) const
{
	if(map && (!supported || !nameModeSupported))
		map->validateTownDevelopmentSerialization(supported, nameModeSupported);
}

void CGameState::validateGovernorResearchSerialization(bool supported) const
{
	if(!map)
		return;
	map->validateGovernorResearchSerialization(supported, &getMagicRules());
	for(const auto & object : map->objects)
	{
		const auto * town = dynamic_cast<const CGTownInstance *>(object.get());
		if(town && town->governorResearch.activeSpell != SpellID::NONE && !players.contains(town->getOwner()))
			throw std::runtime_error("An active Governor research commission requires an existing kingdom");
	}
}

void LobbyStartGame::validateGovernorResearchSerialization(bool supported) const
{
	if(initializedGameState)
		initializedGameState->validateGovernorResearchSerialization(supported);
}
