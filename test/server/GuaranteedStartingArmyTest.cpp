/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "battles/HeroCommandFixture.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CRandomGenerator.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/StartInfo.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/creature/NewHorizonsAssimilation.h"
#include "../../lib/entities/hero/HeroStartingProjection.h"
#include "../../lib/mapObjects/army/CSimpleArmy.h"

namespace
{
/// Every count roll at one end of its authored range; the stack roll passes any chance of 100.
class EdgeRolls final : public vstd::RNG
{
	bool maximum;
public:
	explicit EdgeRolls(bool maximum_) : maximum(maximum_) {}
	int nextInt(int lower, int upper) override { return maximum ? upper : lower; }
	int64_t nextInt64(int64_t lower, int64_t upper) override { return maximum ? upper : lower; }
	double nextDouble(double lower, double upper) override { return maximum ? upper : lower; }
	int nextInt(int upper) override { return maximum ? upper : 0; }
	int64_t nextInt64(int64_t upper) override { return maximum ? upper : 0; }
	double nextDouble(double upper) override { return maximum ? upper : 0; }
	int nextInt() override { return maximum ? std::numeric_limits<int>::max() : 0; }
	int nextBinomialInt(int coinsCount, double) override { return maximum ? coinsCount : 0; }
};

/// Every hero type starts with all three authored stacks under each Leadership rule.
class GuaranteedStartingArmyTest : public HeroCommandFixture, public ::testing::WithParamInterface<LeadershipMode>
{
protected:
	/// False leaves the installed setting in force, so the shipped configuration is what rolls.
	bool overrideChances = true;

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		if(!overrideChances)
			return;
		JsonNode chances;
		for(int stack = 0; stack < 3; ++stack)
			chances.Vector().emplace_back(100);
		loaded->overrideGameSetting(EGameSettings::HEROES_STARTING_STACKS_CHANCES, chances);
	}
	void configureWorldInitialization(StartInfo & info, GameRandomizer & rng) const override
	{
		info.extraOptionsInfo.leadershipMode = GetParam();
		rng.setSeed(seed);
	}
	void prepare()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PlayerColor(0)).playerActive(PlayerColor(1))
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:christian")), PlayerColor(0)).heroExperience(0)
			.hero({7, 7, 0}, HeroTypeID(HeroTypeID::decode("core:aislinn")), PlayerColor(1));
		startWithMap(std::move(builder));
		ASSERT_EQ(gameState()->leadershipMode, GetParam());
	}

	/// Creatures only; a listed war machine is an artifact, never a stack.
	static size_t authoredCreatureStacks(const CGHeroInstance & hero)
	{
		size_t result = 0;
		for(const auto & row : hero.getHeroType()->initialArmy)
			if(row.creature.hasValue() && row.creature.toCreature()->warMachine == ArtifactID::NONE)
				++result;
		return result;
	}

	void expectLegalArmy(const CGHeroInstance & hero) const
	{
		EXPECT_GE(hero.stacksCount(), 1) << "a generated hero is never empty";
		int64_t creatures = 0;
		for(const auto & [slot, stack] : hero.Slots())
		{
			EXPECT_GT(stack->getCount(), 0);
			EXPECT_EQ(stack->getCreature()->warMachine, ArtifactID::NONE);
			creatures += stack->getCount();
		}
		EXPECT_GE(creatures, 1);
		if(newHorizonsHeroes::hardLeadership::active(hero))
		{
			const auto army = newHorizonsHeroes::hardLeadership::slotsOf(hero);
			for(const auto & limit : newHorizonsHeroes::hardLeadership::limits(hero, army))
			{
				// The only tolerated overflow is the single creature kept for a hero who can command none.
				const bool keptOne = hero.stacksCount() == 1 && limit.count == 1;
				EXPECT_TRUE(!limit.overLimit() || keptOne) << limit.creature.toCreature()->getJsonKey()
					<< " " << limit.count << " above Hard maximum " << limit.maximum;
			}
		}
		expectFullArmy(hero);
	}

	/// The creature a listed row places, after the default starting substitutions.
	static CreatureID placedCreature(const CGHeroInstance & hero, CreatureID authored)
	{
		return newHorizonsHeroes::defaultStartingArmyCreature(*hero.getHeroType(), hero.getCapabilityRules(), authored,
			newHorizonsCreatures::isCommandSpecialistCreature(*hero.getHeroType(), hero.getPrimaryGrowthRules(),
				hero.getMagicRules(), hero.getCreatureLineSpecialtyTarget(), authored));
	}

	/// Every listed creature row is in the army. Hard Leadership may leave out only a creature the hero cannot command.
	void expectFullArmy(const CGHeroInstance & hero) const
	{
		const bool hard = newHorizonsHeroes::hardLeadership::active(hero);
		size_t expectedStacks = 0;
		for(const auto & row : hero.getHeroType()->initialArmy)
		{
			if(!row.creature.hasValue() || row.creature.toCreature()->warMachine != ArtifactID::NONE)
				continue;
			const auto creature = placedCreature(hero, row.creature);
			const auto capacity = hero.getLeadershipSlotCapacity(creature);
			if(hard && capacity && capacity->maximum <= 0)
				continue;
			++expectedStacks;
			bool present = false;
			for(const auto & [slot, stack] : hero.Slots())
				present = present || stack->getCreatureID() == creature;
			EXPECT_TRUE(present) << creature.toCreature()->getJsonKey() << " is listed and commandable but missing";
		}
		if(hard)
			EXPECT_GE(hero.stacksCount(), std::max<size_t>(expectedStacks, 1));
		else
			EXPECT_EQ(hero.stacksCount(), authoredCreatureStacks(hero)) << "one stack per listed creature row";
	}

	void expectMachines(const CGHeroInstance & hero) const
	{
		for(const auto & row : hero.getHeroType()->initialArmy)
		{
			if(!row.creature.hasValue() || row.creature.toCreature()->warMachine == ArtifactID::NONE)
				continue;
			const auto * machine = row.creature.toCreature()->warMachine.toArtifact();
			ASSERT_NE(machine, nullptr);
			const auto slot = machine->getPossibleSlots().at(ArtBearer::HERO).front();
			const auto * worn = hero.getArt(slot);
			ASSERT_NE(worn, nullptr) << "listed war machine " << machine->getJsonKey() << " was not granted";
			EXPECT_EQ(worn->getType()->getWarMachine(), row.creature) << worn->getType()->getJsonKey();
		}
		// The same rule CGHeroInstance::usesGuaranteedDefaultTent applies for a fresh world.
		if(newHorizonsHeroes::defaultStartingFirstAidTent(*hero.getHeroType(), hero.getPrimaryGrowthRules(),
			hero.cb->getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES)))
		{
			const auto * tent = hero.getArt(ArtifactPosition::MACH3);
			ASSERT_NE(tent, nullptr) << "the guaranteed Tent does not depend on a stack roll";
			EXPECT_EQ(tent->getType()->getWarMachine(), CreatureID(CreatureID::FIRST_AID_TENT));
		}
	}
};

std::string modeName(const ::testing::TestParamInfo<LeadershipMode> & info)
{
	return leadershipModes::key(info.param);
}
}

TEST(GuaranteedStartingArmyDefaults, EveryStartingStackIsCertain)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA(); // the installed settings load with the game data
	const auto chances = LIBRARY->settingsHandler->getVector(EGameSettings::HEROES_STARTING_STACKS_CHANCES);
	ASSERT_EQ(chances.size(), 3u);
	for(const auto chance : chances)
		EXPECT_EQ(chance, 100);
}

// Needs no original game data: the shipped file itself must make every stack certain.
TEST(GuaranteedStartingArmyDefaults, ShippedConfigurationMakesEveryStartingStackCertain)
{
	const JsonNode installed(JsonPath::builtin("config/gameConfig"));
	const auto & chances = installed["settings"]["heroes"]["startingStackChances"].Vector();
	ASSERT_EQ(chances.size(), 3u);
	for(const auto & chance : chances)
		EXPECT_EQ(chance.Integer(), 100);
}

TEST(GuaranteedStartingArmyDefaults, PreviewStatesAChanceOnlyWhenAStackIsUncertain)
{
	newHorizonsHeroes::StartingHeroProjection start;
	start.army.resize(3);
	EXPECT_TRUE(newHorizonsHeroes::startingArmyIsCertain(start, {100, 100, 100}));
	EXPECT_FALSE(newHorizonsHeroes::startingArmyIsCertain(start, {100, 88, 25}));
	EXPECT_FALSE(newHorizonsHeroes::startingArmyIsCertain(start, {100, 100})) << "a row without a chance is never rolled";
}

TEST_P(GuaranteedStartingArmyTest, EveryHeroTypeReceivesALegalFullStartOnTheMapAndInTheTavernPool)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	size_t checked = 0;
	for(const auto & type : LIBRARY->heroh->objects)
	{
		if(!type)
			continue;
		// The two authored heroes took the map path; every other one is a tavern-pool hero, as hired.
		auto * hero = gameState()->getMap().getHero(type->getId());
		if(!hero)
			hero = gameState()->getMap().tryGetFromHeroPool(type->getId());
		if(!hero)
			continue; // unavailable portraits and campaign-only types never roll an army
		SCOPED_TRACE(type->getJsonKey());
		++checked;
		expectLegalArmy(*hero);
		expectMachines(*hero);

		std::vector<std::unique_ptr<vstd::RNG>> rolls;
		rolls.push_back(std::make_unique<EdgeRolls>(false));
		rolls.push_back(std::make_unique<EdgeRolls>(true));
		for(int rollSeed = 1; rollSeed <= 6; ++rollSeed)
			rolls.push_back(std::make_unique<CRandomGenerator>(rollSeed));
		for(size_t roll = 0; roll < rolls.size(); ++roll)
		{
			SCOPED_TRACE(roll == 0 ? "minimum counts" : roll == 1 ? "maximum counts" : "seed " + std::to_string(roll - 1));
			hero->clearSlots();
			ASSERT_NO_THROW(hero->initArmy(*rolls[roll]));
			expectLegalArmy(*hero);
			expectMachines(*hero);

			// The tavern and lobby preview fills a detached army and grants nothing.
			CSimpleArmy preview;
			EdgeRolls previewRolls(roll != 0);
			ASSERT_NO_THROW(hero->initArmy(previewRolls, &preview));
			if(!newHorizonsHeroes::hardLeadership::active(*hero))
				EXPECT_FALSE(preview.army.empty());
			for(const auto & [slot, stack] : preview.army)
			{
				EXPECT_GT(stack.second, 0);
				EXPECT_EQ(stack.first.toCreature()->warMachine, ArtifactID::NONE);
			}
		}
	}
	EXPECT_GT(checked, 100u) << "the sweep must reach the whole roster, not a handful of heroes";
}

// A roll of 100 passes only a chance of 100, so this fails as soon as the shipped setting drops a stack.
TEST_P(GuaranteedStartingArmyTest, TheInstalledSettingGivesEveryHeroTheFullStartOnTheWorstRoll)
{
	overrideChances = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	size_t checked = 0;
	for(const auto & type : LIBRARY->heroh->objects)
	{
		if(!type)
			continue;
		auto * hero = gameState()->getMap().getHero(type->getId());
		if(!hero)
			hero = gameState()->getMap().tryGetFromHeroPool(type->getId());
		if(!hero)
			continue;
		SCOPED_TRACE(type->getJsonKey());
		++checked;
		hero->clearSlots();
		EdgeRolls worstRoll(true);
		ASSERT_NO_THROW(hero->initArmy(worstRoll));
		expectLegalArmy(*hero);
	}
	EXPECT_GT(checked, 100u);
}

INSTANTIATE_TEST_SUITE_P(EveryLeadershipMode, GuaranteedStartingArmyTest,
	::testing::Values(LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD), modeName);
