/*
 * OwnedBonusEnvelopeSerializationTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "../../serializer/PreCaravanWorldFixture.h"
#include "BattleTestFixture.h"
#include "BattleStartSnapshotFixture.h"
#include "FullGameSnapshotTypes.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/mapObjects/CRewardableObject.h"
#include "../../../lib/mapObjectConstructors/AObjectTypeHandler.h"
#include "../../../lib/entities/artifact/CArtifactInstance.h"
#include "../../../lib/mapObjects/army/CCommanderInstance.h"

namespace ownedBonusEnvelopeSerializationTest
{

namespace
{
constexpr auto previous = static_cast<ESerializationVersion>(1144);
std::shared_ptr<Bonus> marker()
{
	return std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION, BonusSource::OTHER, 20, BonusSourceID());
}
template<typename T> void expectOldWritable(T & value)
{
	CMemorySerializer wire;
	wire.oser.version = previous;
	ASSERT_NO_THROW(wire.oser & value);
	EXPECT_FALSE(wire.extractBuffer().empty());
}
template<typename T> void expectOldPrefixRejected(T & value)
{
	CMemorySerializer wire;
	wire.oser.version = previous;
	EXPECT_THROW(wire.oser & value, std::runtime_error);
	EXPECT_TRUE(wire.extractBuffer().empty());
}

class OwnedBonusEnvelopeTest : public BattleTestFixture
{
protected:
	bool plainWorld = false;
	void mapLoaded(CMap * loaded) override
	{
		BattleTestFixture::mapLoaded(loaded);
		if(plainWorld)
		{
			historicalWorldTest::preparePlainWorld(*loaded);
			return;
		}
		JsonNode rules(JsonPath::builtin("config/newHorizonsHeroes"));
		// Keep real first-six/core captures, but remove the unrelated1145 policy.
		rules["additionalSpecialties"].Struct().erase("ordinaryCreatureSpecialties");
		rules.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, rules);
	}
};




enum class WorldOwner { HERO, SLOT, COMMANDER, PLAYER, PLAYER_BATTLE, TEAM, GLOBAL, ARTIFACT, POOL_HERO, TOWN, TOWN_VIS };
class OwnedWorldEnvelopeTest : public OwnedBonusEnvelopeTest, public ::testing::WithParamInterface<WorldOwner>
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		OwnedBonusEnvelopeTest::mapLoaded(loaded);
		if(GetParam() == WorldOwner::COMMANDER)
		{
			JsonNode enabled;
			enabled.Bool() = true;
			loaded->overrideGameSetting(EGameSettings::MODULE_COMMANDERS, enabled);
		}
	}
};


std::shared_ptr<Bonus> nestedCapability(int kind)
{
	auto child = marker();
	if(kind == 0) child->val = 0;
	if(kind == 2)
	{
		child->type = BonusType::STACKS_SPEED;
		auto filter = std::make_shared<UnitAdjacentLimiter>();
		filter->targetUnit = CreatureID(0);
		filter->filter.relationship = AdjacentUnitFilter::Relationship::SAME_ARMY;
		child->limiter = filter;
	}
	auto outer = marker();
	outer->type = BonusType::STACKS_SPEED;
	BonusParametersOnCombatEvent event;
	event.effects.push_back(BonusParametersOnCombatEvent::CombatEffectBonus{child, false});
	outer->parameters = std::make_shared<BonusParameters>(event);
	return outer;
}



}
}
