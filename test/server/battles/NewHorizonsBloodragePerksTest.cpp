/*
 * NewHorizonsBloodragePerksTest.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../PerkTestSetup.h"
#include "BattleTestFixture.h"
#include "NewHorizonsBloodrageLegacyFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/NewHorizonsBloodrage.h"
#include "../../../lib/spells/NewHorizonsMagic.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/CGameHandler.h"

namespace newHorizonsBloodragePerksTest
{

namespace
{
constexpr std::string_view BLOODRAGE_SKILL = "new-horizons:bloodrage";
constexpr std::string_view WAR_DRUMS = "new-horizons:bloodrage.warDrums";
constexpr std::string_view FURY_UNBOUND = "new-horizons:bloodrage.furyUnbound";
constexpr std::string_view ENDLESS_BLOODSHED = "new-horizons:bloodrage.endlessBloodshed";

class BloodragePerksEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit BloodragePerksEnvironment(std::shared_ptr<CGameState> state_) : state(std::move(state_)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};

class NewHorizonsBloodragePerksTest : public BattleTestFixture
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
		JsonNode rules(JsonPath::builtin("config/newHorizonsPerks"));
		int activated = 0;
		for(auto & perk : rules["skills"][std::string(BLOODRAGE_SKILL)]["perks"].Vector())
		{
			const auto id = perk["id"].String();
			if(id == FURY_UNBOUND || id == ENDLESS_BLOODSHED)
			{
				const auto status = perk["effect"]["status"].String();
				if(status != "planned" && status != "active")
					throw std::runtime_error("Bloodrage test perk must be planned or active in canonical content");
				perk["effect"]["status"].String() = "active";
				++activated;
			}
		}
		if(activated != 2)
			throw std::runtime_error("Missing Fury Unbound or Endless Bloodshed registry entry");
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(rules));
	}

	SecondarySkill bloodrageSkill() const
	{
		const int decoded = SecondarySkill::decode(std::string(BLOODRAGE_SKILL));
		if(decoded < 0)
			throw std::runtime_error("Missing New Horizons Bloodrage skill");
		return SecondarySkill(decoded);
	}

	void acceptPerk(CGHeroInstance * hero, std::string_view perkId)
	{
		const auto rankLookup = [hero](const std::string & skill)
		{
			return hero->getPerkSkillRank(skill);
		};
		for(uint64_t seed = 0; seed < perkTestSetup::seedLimit(hero->getPerkState(), 4096); ++seed)
		{
			const auto offers = perkTestSetup::forSkill(hero->getPerkState(), BLOODRAGE_SKILL, rankLookup, seed, hero->getPerkOfferWeightContext());
			for(size_t choice = 0; choice < offers.size(); ++choice)
			{
				if(offers[choice].selection.skillId == BLOODRAGE_SKILL
					&& offers[choice].selection.perkId == perkId)
				{
					gameHandler->levelUpHero(hero, offers, choice, seed);
					ASSERT_TRUE(hero->hasActivePerk(std::string(BLOODRAGE_SKILL), std::string(perkId)));
					return;
				}
			}
		}
		FAIL() << "No legal Bloodrage perk offer for " << perkId;
	}

	void selectBasicWarDrums(CGHeroInstance * hero)
	{
		hero->setSecSkillLevel(bloodrageSkill(), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		acceptPerk(hero, WAR_DRUMS);
	}

	void selectAdvancedFury(CGHeroInstance * hero)
	{
		hero->setSecSkillLevel(bloodrageSkill(), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		acceptPerk(hero, FURY_UNBOUND);
	}

	void selectExpertEndless(CGHeroInstance * hero)
	{
		hero->setSecSkillLevel(bloodrageSkill(), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		acceptPerk(hero, ENDLESS_BLOODSHED);
	}

	void selectFullBloodrage(CGHeroInstance * hero)
	{
		selectBasicWarDrums(hero);
		selectAdvancedFury(hero);
		selectExpertEndless(hero);
	}

	void removeStartingUnits()
	{
		const int attackerOpeningBloodrage = battle()->getBloodrageDamagePercent(BattleSide::ATTACKER);
		const int defenderOpeningBloodrage = battle()->getBloodrageDamagePercent(BattleSide::DEFENDER);
		BattleUnitsChanged changes;
		changes.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			changes.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		if(!changes.changedStacks.empty())
			gameHandler->sendAndApply(changes);
		// Fixture setup removes the army stacks, and authoritative removals count
		// as Bloodrage casualties. Restore only these setup-generated increments.
		battle()->getSide(BattleSide::ATTACKER).bloodrageDamagePercent = attackerOpeningBloodrage;
		battle()->getSide(BattleSide::DEFENDER).bloodrageDamagePercent = defenderOpeningBloodrage;
	}

	std::shared_ptr<Bonus> morale(CStack * stack, int value)
	{
		auto result = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MORALE,
			BonusSource::OTHER, value, BonusSourceID());
		stack->addNewBonus(result);
		return result;
	}

	int minimumMorale() const
	{
		const auto captured = newHorizonsMagic::moraleLimits(battle()->getMagicRules());
		return captured ? captured->first
			: -static_cast<int>(LIBRARY->engineSettings()->getVector(EGameSettings::COMBAT_BAD_MORALE_CHANCE).size());
	}

	void kill(const std::vector<CStack *> & targets)
	{
		StacksInjured injury;
		injury.battleID = BattleID(0);
		for(const auto * target : targets)
		{
			auto & attacked = injury.stacks.emplace_back();
			attacked.stackAttacked = target->unitId();
			attacked.damageAmount = target->getAvailableHealth();
			target->prepareAttacked(attacked, gameHandler->getRandomGenerator());
			ASSERT_TRUE(attacked.killed());
			ASSERT_FALSE(attacked.willRebirth());
		}
		gameHandler->sendAndApply(injury);
	}
};

class NewHorizonsBloodragePerksLegacySerializationTest : public NewHorizonsBloodragePerksTest
{
protected:
	void startBattle()
	{
		BattleTestFixture::startBattle();
		historicalBloodrageFixture::capturePreArmyValueSnapshot(*battle());
	}

	void mapLoaded(CMap * loaded) override
	{
		NewHorizonsBloodragePerksTest::mapLoaded(loaded);
		historicalBloodrageFixture::captureContext(*loaded);
	}
};
}

TEST_F(NewHorizonsBloodragePerksLegacySerializationTest, LegalOffersUnlockFuryAndExtendedCapWithCurrentSerialization)
{
	startGame();
	EXPECT_FALSE(newHorizonsBloodrage::hasWarDrums(attackerSideHero));
	EXPECT_FALSE(newHorizonsBloodrage::hasFuryUnbound(attackerSideHero));
	EXPECT_FALSE(newHorizonsBloodrage::hasEndlessBloodshed(attackerSideHero));

	selectBasicWarDrums(attackerSideHero);
	EXPECT_TRUE(newHorizonsBloodrage::hasWarDrums(attackerSideHero));
	EXPECT_FALSE(newHorizonsBloodrage::hasFuryUnbound(attackerSideHero));
	EXPECT_EQ(newHorizonsBloodrage::capForHero(attackerSideHero), 20);

	selectAdvancedFury(attackerSideHero);
	EXPECT_TRUE(newHorizonsBloodrage::hasFuryUnbound(attackerSideHero));
	EXPECT_FALSE(newHorizonsBloodrage::hasEndlessBloodshed(attackerSideHero));
	EXPECT_EQ(newHorizonsBloodrage::capForHero(attackerSideHero), 40);

	attackerSideHero->setSecSkillLevel(bloodrageSkill(), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	EXPECT_FALSE(newHorizonsBloodrage::hasEndlessBloodshed(attackerSideHero));
	EXPECT_EQ(newHorizonsBloodrage::capForHero(attackerSideHero), 60)
		<< "Expert rank alone retains the ordinary cap until its perk is selected";
	acceptPerk(attackerSideHero, ENDLESS_BLOODSHED);
	EXPECT_TRUE(newHorizonsBloodrage::hasEndlessBloodshed(attackerSideHero));
	EXPECT_EQ(newHorizonsBloodrage::capForRank(3), 60);
	EXPECT_EQ(newHorizonsBloodrage::capForRank(3, true), 80);
	EXPECT_EQ(newHorizonsBloodrage::capForHero(attackerSideHero), 80);

	startBattle();
	EXPECT_EQ(battle()->getBloodrageCapPercent(BattleSide::ATTACKER), 80);
	EXPECT_EQ(battle()->getBloodrageDamagePercent(BattleSide::ATTACKER), 12)
		<< "Endless Bloodshed changes the cap, not the Expert increment";

	const auto restored = CMemorySerializer::deepCopy(*battle(), gameState().get());
	ASSERT_NE(restored, nullptr);
	EXPECT_EQ(restored->getBloodrageCapPercent(BattleSide::ATTACKER), 80);
	EXPECT_EQ(restored->getBloodrageDamagePercent(BattleSide::ATTACKER), 12);
}

TEST_F(NewHorizonsBloodragePerksLegacySerializationTest, LegacyRankOnlySnapshotRestoresTheOrdinaryExpertCap)
{
	startGame();
	selectBasicWarDrums(attackerSideHero);
	selectAdvancedFury(attackerSideHero);
	attackerSideHero->setSecSkillLevel(bloodrageSkill(), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	ASSERT_FALSE(newHorizonsBloodrage::hasEndlessBloodshed(attackerSideHero));
	ASSERT_EQ(newHorizonsBloodrage::capForHero(attackerSideHero), 60);
	startBattle();
	ASSERT_EQ(battle()->getBloodrageCapPercent(BattleSide::ATTACKER), 60);

	CMemorySerializer legacy;
	legacy.oser.version = ESerializationVersion::BONUS_EFFECT_HOSTILITY;
	legacy.iser.version = ESerializationVersion::BONUS_EFFECT_HOSTILITY;
	legacy.oser & *battle();
	BattleInfo restored(gameState().get());
	legacy.iser & restored;
	EXPECT_EQ(restored.getBloodrageRank(BattleSide::ATTACKER), 3);
	EXPECT_EQ(restored.getBloodrageCapPercent(BattleSide::ATTACKER), 60)
		<< "The older format has rank and counter, so the missing cap falls back to the rank cap";
	EXPECT_EQ(restored.getBloodrageDamagePercent(BattleSide::ATTACKER), 12);
}
}
