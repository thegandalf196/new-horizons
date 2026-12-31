/*
 * HeroCommandFixture.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "BattleTestFixture.h"
#include "../../SpellPointTestUtils.h"
#include "../../hero/HistoricalCapabilityRules.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

class HeroCommandFixture : public BattleTestFixture
{
protected:
	bool useCommands = true;
	bool useRevisedOrders = true; // There are no other rules any more; suites still set it.

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode rules;
		if(useCommands)
		{
			const JsonNode file(JsonPath::builtin("config/newHorizonsCombat"));
			rules = file["combat"]["heroCommands"];
			heroCommands::validateRules(rules);
		}
		loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, rules);
		// A legacy-command fixture must also retain legacy primary ratings.
		// Expanded ratings without their required commands is invalid, not legacy.
		if(!useCommands)
		{
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, JsonNode());
			// Weighted perk offers require the corresponding hero rules.
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, JsonNode());
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, historicalCapabilityRulesV4());
		}
	}

	void prepareCommands(bool spellbook = false)
	{
		startGame();
		if(spellbook)
		{
			giveArtifact(attackerSideHero, ArtifactID::SPELLBOOK, ArtifactPosition::SPELLBOOK);
			attackerSideHero->addSpellToSpellbook(SpellID::HASTE);
			setTestSpellPointTotal(attackerSideHero, 100);
		}
		startBattle();
		beginCombat();
		ASSERT_EQ(battle()->battleGetOwner(battle()->battleActiveUnit()), PlayerColor(0));
	}

	/// A stance, or an Order for (Focus Fire: against) the target.
	bool issue(HeroCommand command, const battle::Unit * target = nullptr)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
			target ? BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, command, target->unitId())
				: BattleAction::makeHeroCommand(BattleSide::ATTACKER, command));
	}

	/// The first living stack that the hero of the left side may mark with Focus Fire.
	const battle::Unit * enemyTarget()
	{
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit->alive() && battle()->battleGetOwner(unit) == PlayerColor(1))
				return unit;
		return nullptr;
	}

	/// Focus Fire is the Order whose recipients are the whole army.
	BattleAction focusFire()
	{
		return BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, enemyTarget()->unitId());
	}

	BattleAction heroAction(int kind)
	{
		if(kind == 1)
			return BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK);
		if(kind == 2)
			return BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::HOLD_THE_LINE);
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = BattleSide::ATTACKER;
		action.spell = SpellID::HASTE;
		action.aimToUnit(battle()->battleActiveUnit());
		return action;
	}

	void advanceRound()
	{
		BattleNextRound next;
		next.battleID = BattleID(0);
		gameHandler->sendAndApply(next);
	}
};
