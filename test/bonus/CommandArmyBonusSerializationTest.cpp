/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/battle/CommandArmyBonuses.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/CBonusSystemNode.h"
#include "../../lib/bonuses/Limiters.h"
#include "../../lib/bonuses/OwnedBonusCaptureCodec.h"
#include "../../lib/bonuses/OwnedBonusPayloads.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/entities/hero/NewHorizonsSpecialtySerialization.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace
{
using Version = ESerializationVersion;
auto capabilities(Version version)
{
	CMemorySerializer wire;
	wire.oser.version = version;
	return newHorizonsHeroes::SpecialtySerializationContext::fromHandler(wire.oser);
}
std::vector<Bonus> projected()
{
	newHorizonsHeroes::CommandSlotModifiers values;
	values.enhancements.attack = 2;
	values.enhancements.maximumHealthPercent = 10;
	values.enhancements.magicalReductionPercent = 30;
	values.authority.magicalReductionPercent = 10;
	values.authority.directAttackDamagePercent = 15;
	return commandArmyBonuses::project(values);
}
template<class T>
void rejectsBeforePrefix(T & source, Version version)
{
	CMemorySerializer wire;
	wire.oser.version = version;
	EXPECT_THROW(wire.oser & source, std::runtime_error);
	EXPECT_TRUE(wire.extractBuffer().empty());
}
}

TEST(CommandArmyBonusSerialization, Current1158ClonesOwnProjectionWithAliasesAndNoNativeFallback)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto codec = OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_COMMAND_AUTHORITY,
		capabilities(Version::NEW_HORIZONS_COMMAND_AUTHORITY));
	ASSERT_EQ(codec.version(), Version::NEW_HORIZONS_COMMAND_AUTHORITY);
	ASSERT_EQ(OwnedBonusCaptureCodec::current().version(), Version::NEW_HORIZONS_HAZARDOUS_BEASTS);
	const auto bonuses = projected();
	ASSERT_EQ(bonuses.size(), 5u);
	for(const auto & bonus : bonuses)
	{
		ASSERT_TRUE(commandArmyBonuses::isProjectedBonus(bonus));
		auto source = std::make_shared<Bonus>(bonus);
		const auto legacy = ownedBonusPayloads::copy({source, source}, codec);
		ASSERT_EQ(legacy->roots().size(), 2u);
		EXPECT_EQ(legacy->roots()[0], legacy->roots()[1]);
		EXPECT_NE(legacy->roots()[0], source);
		ASSERT_TRUE(legacy->roots()[0]);
		EXPECT_EQ(legacy->roots()[0]->stacking, bonus.stacking);
		EXPECT_EQ(legacy->roots()[0]->val, bonus.val);
		EXPECT_EQ(legacy->roots()[0]->type, bonus.type);
		EXPECT_EQ(legacy->roots()[0]->valType, bonus.valType);
		EXPECT_TRUE(commandArmyBonuses::isProjectedBonus(*legacy->roots()[0]));
		const auto copied = ownedBonusPayloads::copy({source, source});
		ASSERT_EQ(copied->roots().size(), 2u);
		EXPECT_EQ(copied->roots()[0], copied->roots()[1]);
		EXPECT_NE(copied->roots()[0], source);
		EXPECT_EQ(copied->roots()[0]->stacking, bonus.stacking);
		EXPECT_EQ(copied->roots()[0]->val, bonus.val);
		EXPECT_EQ(copied->roots()[0]->type, bonus.type);
		EXPECT_EQ(copied->roots()[0]->valType, bonus.valType);
		EXPECT_TRUE(commandArmyBonuses::isProjectedBonus(*copied->roots()[0]));
	}
}

TEST(CommandArmyBonusSerialization, NestedProjectionRoundTripsAtCurrentVersion)
{
	auto child = std::make_shared<Bonus>(projected().front());
	BonusParametersOnCombatEvent event;
	event.effects.push_back(BonusParametersOnCombatEvent::CombatEffectBonus{child, false});
	Bonus outer(BonusDuration::ONE_BATTLE, BonusType::LUCK, BonusSource::OTHER, 1, BonusSourceID());
	outer.parameters = std::make_shared<BonusParameters>(event);
	CMemorySerializer current;
	ASSERT_NO_THROW(current.oser & outer);
	Bonus restored;
	ASSERT_NO_THROW(current.iser & restored);
	ASSERT_TRUE(restored.parameters);
	const auto * effects = restored.parameters->combatEffects();
	ASSERT_NE(effects, nullptr);
	ASSERT_EQ(effects->effects.size(), 1u);
	const auto nested = std::get<BonusParametersOnCombatEvent::CombatEffectBonus>(effects->effects.front()).bonus;
	ASSERT_TRUE(nested);
	EXPECT_TRUE(commandArmyBonuses::isProjectedBonus(*nested));
}

TEST(CommandArmyBonusSerialization, PartialMasksCannotAdmit1158)
{
	const auto current = capabilities(Version::NEW_HORIZONS_COMMAND_AUTHORITY);
	const auto native = capabilities(Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN);
	EXPECT_NE(current, native);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_COMMAND_AUTHORITY, native), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN, current), std::invalid_argument);
	auto partial = current;
	partial.nativeRulesRedesign = false;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceCapabilities(partial), std::invalid_argument);
	partial = current;
	partial.adjacencyFilters = false;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceCapabilities(partial), std::invalid_argument);
}

TEST(CommandArmyBonusSerialization, Native1157KeepsItsNativeBonusEnvelope)
{
	const auto native = OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN,
		capabilities(Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN));
	auto source = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::MAGICAL_DAMAGE_IMMUNITY,
		BonusSource::OTHER, 1, BonusSourceID());
	const auto copied = ownedBonusPayloads::copy({source}, native);
	ASSERT_EQ(copied->roots().size(), 1u);
	EXPECT_NE(copied->roots().front(), source);
	EXPECT_EQ(copied->roots().front()->type, BonusType::MAGICAL_DAMAGE_IMMUNITY);
}
