/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BattleTestFixture.h"
#include "../../battle/ResistanceTestRules.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/StartInfo.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsFocusMagic.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/filesystem/ResourcePath.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

class MagicShotStrikeFixture : public BattleTestFixture
{
protected:
	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode rules(JsonPath::builtin("config/newHorizonsMagic"));
		resistanceRulesForTests::optIn(rules);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		// Keep damage independent of the number of units deployed in each row.
		info.extraOptionsInfo.leadershipMode = LeadershipMode::NO;
	}

	static void train(CGHeroInstance * hero, const std::string & name, std::initializer_list<const char *> perks)
	{
		const std::string skill = "new-horizons:" + name;
		const int decoded = SecondarySkill::decode(skill);
		ASSERT_GE(decoded, 0);
		int rank = 0;
		for(const auto * perk : perks)
		{
			const std::string id = skill + "." + perk;
			hero->setSecSkillLevel(SecondarySkill(decoded), ++rank, ChangeValueMode::ABSOLUTE);
			hero->applyPerkSelection({skill, id});
			ASSERT_TRUE(hero->hasActivePerk(skill, id)) << id;
		}
	}

	static void grant(CStack * unit, BonusType type, int value, const BonusSubtypeID & subtype = BonusSubtypeID())
	{
		unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type,
			BonusSource::OTHER, value, BonusSourceID(), subtype));
	}

	void convertWithFocusMagic(CStack * unit)
	{
		ASSERT_FALSE(unit->isShooter());
		const SpellID spell(SpellID::decode(newHorizonsFocusMagic::SPELL));
		ASSERT_TRUE(spell.hasValue());
		SetStackEffect effect;
		effect.battleID = battle()->getBattleID();
		effect.toAdd.emplace_back(unit->unitId(), newHorizonsFocusMagic::magicShotEnchantment(*unit, spell, 1));
		gameHandler->sendAndApply(effect);
		auto state = unit->acquireState();
		state->shots.reset();
		BattleUnitsChanged changed;
		changed.battleID = battle()->getBattleID();
		UnitChanges update(unit->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);
		ASSERT_TRUE(newHorizonsFocusMagic::active(*unit));
		ASSERT_GT(unit->shots.available(), 0);
	}

	void shoot(CStack * source, CStack * target)
	{
		const auto count = server.attacks.size();
		battle()->activeStack = source->unitId();
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(battle()->getBattleID(),
			battle()->sideToPlayer(source->unitSide()), BattleAction::makeShotAttack(source, target)));
		ASSERT_EQ(server.attacks.size(), count + 1);
		const auto & packet = server.attacks.back();
		ASSERT_TRUE(packet.shot());
		ASSERT_EQ(packet.stackAttacking, source->unitId());
		ASSERT_FALSE(packet.bsa.empty());
		ASSERT_EQ(packet.bsa.front().stackAttacked, target->unitId());
		ASSERT_GT(packet.bsa.front().damageAmount, 0);
	}
};
