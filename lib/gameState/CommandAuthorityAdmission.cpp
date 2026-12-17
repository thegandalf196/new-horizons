/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameState.h"
#include "../StartInfo.h"
#include "../GameSettings.h"
#include "../mapping/CMap.h"
#include "../campaign/CampaignState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../CPlayerState.h"
#include "../entities/hero/NewHorizonsCommandAdmission.h"
#include "../battle/BattleInfo.h"

void BattleInfo::validateCommandCaptureSerialization(bool revisedOrders, bool nativeRules) const
{
	heroCommands::validateRevisedRulesSerialization(heroCommandRules, revisedOrders);
	newHorizonsCommand::validateRulesSerialization(heroCommandRules, nativeRules);
	newHorizonsElementalAttunement::validateSpellMetadataSerialization(magicRules, nativeRules);
	newHorizonsMagic::validateMagicArrowChargeSerialization(magicRules, nativeRules);
	heroCommands::validateRules(heroCommandRules);
}

void CampaignState::validateCommandPools(const CampaignPoolType & scenarios, const GlobalPoolType & global)
{
	for(const auto & [scenario, pool] : scenarios)
		for(const auto & hero : pool)
			newHorizonsHeroes::validateCommandCrossover(hero);
	for(const auto & [id, hero] : global)
		newHorizonsHeroes::validateCommandCrossover(hero);
}

void CampaignState::validateCommandSerialization() const
{
	validateCommandPools(scenarioHeroPool, globalHeroPool);
}

void StartInfo::validateCommandSerialization() const
{
	if(campState)
		campState->validateCommandSerialization();
}

void CMap::validateCommandSerialization() const
{
	gameSettings->validateCommandSerialization();
	for(const auto & hero : heroesPool)
		if(hero)
			hero->validateCommandSerialization();
	for(const auto & object : objects)
	{
		if(const auto * hero = dynamic_cast<const CGHeroInstance *>(object.get()))
			hero->validateCommandSerialization();
		if(const auto * mine = dynamic_cast<const CGMine *>(object.get()))
			mine->validateCompanyDefenseSerialization();
	}
}

void CGameState::validateCommandSerialization() const
{
	for(const auto & [player, state] : players)
		state.estates.validate();
	newHorizonsHeroes::validateArmyCommandSerialization(heroCapabilityRules);
	if(map)
		map->validateCommandSerialization();
	if(scenarioOps)
		scenarioOps->validateCommandSerialization();
	if(initialOpts && initialOpts != scenarioOps)
		initialOpts->validateCommandSerialization();
}
