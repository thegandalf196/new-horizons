/*
 * BonusNestedCapabilitySerializationTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/BonusList.h"
#include "../../lib/bonuses/CBonusSystemNode.h"
#include "../../lib/bonuses/Limiters.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace
{
constexpr auto previous = ESerializationVersion::NEW_HORIZONS_ORDINARY_CREATURE_SPECIALTIES;
constexpr auto introduced = ESerializationVersion::NEW_HORIZONS_ADJACENCY_FILTERS;
static_assert(static_cast<int>(previous) == 1144 && static_cast<int>(introduced) == 1145);
Bonus ordinary()
{
	return {BonusDuration::PERMANENT, BonusType::STACKS_SPEED, BonusSource::OTHER, 7, BonusSourceID()};
}
std::shared_ptr<Bonus> marker(int value)
{
	auto bonus = std::make_shared<Bonus>(ordinary());
	bonus->type = BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION;
	bonus->val = value;
	return bonus;
}
std::shared_ptr<BonusParameters> effects(std::shared_ptr<const Bonus> child)
{
	BonusParametersOnCombatEvent event;
	event.effects.push_back(BonusParametersOnCombatEvent::CombatEffectBonus{std::make_shared<Bonus>(ordinary()), false});
	event.effects.push_back(BonusParametersOnCombatEvent::CombatEffectBonus{child, true});
	return std::make_shared<BonusParameters>(event);
}
template<typename T> void rejectBeforePrefix(T &) {}
template<typename T> void roundtrip(T & source, bool supported)
{
	CMemorySerializer wire;
	if(!supported) wire.oser.version = wire.iser.version = previous;
	ASSERT_NO_THROW(wire.oser & source);
	T restored;
	ASSERT_NO_THROW(wire.iser & restored);
	EXPECT_FALSE(wire.extractBuffer().empty());
}
template<typename T> void reject1145WireAs1144(T & source)
{
	// Later nested Bonus tails shift the next element in a 1144 reader.
	// Use the adjacent wire layout to isolate the new enum or subtype.
	CMemorySerializer wire;
	wire.oser.version = introduced;
	ASSERT_NO_THROW(wire.oser & source);
	wire.iser.version = previous;
	T restored;
	EXPECT_THROW(wire.iser & restored, std::runtime_error);
}

TEST(BonusNestedCapabilitySerialization, ParametersAndOuterBonusRejectNestedEnumIncludingZero)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const int value : {0, 20})
	{
		auto source = ordinary();
		auto parameters = effects(marker(value));
		source.parameters = parameters;
		rejectBeforePrefix(source);
		rejectBeforePrefix(*parameters);
		CMemorySerializer current;
		ASSERT_NO_THROW(current.oser & source);
		Bonus restored;
		ASSERT_NO_THROW(current.iser & restored);
		ASSERT_TRUE(restored.parameters);
		const auto * event = restored.parameters->combatEffects();
		ASSERT_NE(event, nullptr);
		ASSERT_EQ(event->effects.size(), 2u);
		const auto & nested = std::get<BonusParametersOnCombatEvent::CombatEffectBonus>(event->effects[1]);
		ASSERT_TRUE(nested.bonus);
		EXPECT_EQ(nested.bonus->type, BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION);
		EXPECT_EQ(nested.bonus->val, value);
		EXPECT_TRUE(nested.targetEnemy);
		roundtrip(*parameters, true);
		reject1145WireAs1144(source);
		reject1145WireAs1144(*parameters);
	}
}

TEST(BonusNestedCapabilitySerialization, NestedFilterOnlyBonusProtectsParametersListAndNode)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto child = std::make_shared<Bonus>(ordinary());
	auto filter = std::make_shared<UnitAdjacentLimiter>();
	filter->targetUnit = CreatureID(0);
	filter->filter.relationship = AdjacentUnitFilter::Relationship::SAME_ARMY;
	child->limiter = filter;
	auto outer = std::make_shared<Bonus>(ordinary());
	outer->parameters = effects(child);
	BonusList list;
	list.push_back(outer);
	CBonusSystemNode node(BonusNodeType::ARMY);
	node.addNewBonus(outer);
	rejectBeforePrefix(*outer);
	rejectBeforePrefix(list);
	rejectBeforePrefix(node);
	roundtrip(*outer, true);
}

TEST(BonusNestedCapabilitySerialization, OrdinaryNestedPayloadSupportsBothVersionsAndNullSpellJsonAlternatives)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto source = ordinary();
	auto parameters = effects(std::make_shared<Bonus>(ordinary()));
	auto & event = parameters->toCustom<BonusParametersOnCombatEvent>();
	event.effects.push_back(BonusParametersOnCombatEvent::CombatEffectBonus{});
	event.effects.push_back(BonusParametersOnCombatEvent::CombatEffectSpell{SpellID(0), 1, false});
	source.parameters = parameters;
	roundtrip(source, false);
	roundtrip(source, true);
	CMemorySerializer adjacent, old;
	adjacent.oser.version = introduced;
	old.oser.version = previous;
	ASSERT_NO_THROW(adjacent.oser & source);
	ASSERT_NO_THROW(old.oser & source);
	EXPECT_EQ(adjacent.extractBuffer(), old.extractBuffer());
	JsonNode text;
	text["uninterpreted"].String() = "TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION";
	source.parameters = std::make_shared<BonusParameters>(text);
	roundtrip(source, false);
	roundtrip(source, true);
}

TEST(BonusNestedCapabilitySerialization, SharedAliasesAndCyclesTerminateAndRetainIdentity)
{
	auto root = std::make_shared<Bonus>(ordinary());
	auto child = std::make_shared<Bonus>(ordinary());
	root->parameters = effects(child);
	child->parameters = effects(root);
	// Repeated child alias and a cycle use pointer identity, never inherited graph links.
	auto parameters = std::const_pointer_cast<BonusParameters>(root->parameters);
	parameters->toCustom<BonusParametersOnCombatEvent>().effects.push_back(
		BonusParametersOnCombatEvent::CombatEffectBonus{child, false});
	for(const bool supported : {false, true})
	{
		EXPECT_NO_THROW(root->validateAdjacencyCapabilitySerialization(BonusSerializationContext{supported, true}));
		CMemorySerializer wire;
		if(!supported) wire.oser.version = wire.iser.version = previous;
		ASSERT_NO_THROW(wire.oser & root);
		std::shared_ptr<Bonus> restored;
		ASSERT_NO_THROW(wire.iser & restored);
		const auto * event = restored->parameters->combatEffects();
		ASSERT_NE(event, nullptr);
		const auto a = std::get<BonusParametersOnCombatEvent::CombatEffectBonus>(event->effects[1]).bonus;
		const auto b = std::get<BonusParametersOnCombatEvent::CombatEffectBonus>(event->effects[2]).bonus;
		EXPECT_EQ(a.get(), b.get());
		const auto back = std::get<BonusParametersOnCombatEvent::CombatEffectBonus>(a->parameters->combatEffects()->effects[1]).bonus;
		EXPECT_EQ(back.get(), restored.get());
		std::const_pointer_cast<Bonus>(a)->parameters.reset(); // break restored ownership cycle
	}
	child->type = BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION;
	rejectBeforePrefix(*root);
	child->parameters.reset(); // break source ownership cycle
}

TEST(BonusNestedCapabilitySerialization, DependencyLimiterDirectAggregateAndOuterRejectNewTypeAndTypedSubtype)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	for(const bool subtypeReference : {false, true})
	{
		HasAnotherBonusLimiter source(BonusType::STACKS_SPEED);
		if(subtypeReference)
		{
			source.type = BonusType::HATES_TRAIT;
			source.subtype = BonusTypeID(BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION);
			source.isSubtypeRelevant = true;
		}
		else source.type = BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION;
		rejectBeforePrefix(source);
		roundtrip(source, true);
		reject1145WireAs1144(source);
		AllOfLimiter aggregate({std::make_shared<HasAnotherBonusLimiter>(source)});
		rejectBeforePrefix(aggregate);
		roundtrip(aggregate, true);
		reject1145WireAs1144(aggregate);
		auto outer = ordinary();
		outer.limiter = std::make_shared<AllOfLimiter>(aggregate);
		rejectBeforePrefix(outer);
		roundtrip(outer, true);
		reject1145WireAs1144(outer);
		BonusList list;
		list.push_back(std::make_shared<Bonus>(outer));
		rejectBeforePrefix(list);
	}
}

TEST(BonusNestedCapabilitySerialization, TypedHatesTraitSubtypeRejectsWhileSameCustomNumberRemainsSupported)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	auto source = ordinary();
	source.type = BonusType::HATES_TRAIT;
	source.subtype = BonusTypeID(BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION);
	rejectBeforePrefix(source);
	roundtrip(source, true);
	reject1145WireAs1144(source);
	source.subtype = BonusTypeID(BonusType::UNDEAD);
	roundtrip(source, false);
	roundtrip(source, true);
	// Same integer in a different variant alternative is not a BonusType enum reference.
	source.type = BonusType::STACKS_SPEED;
	source.subtype = BonusCustomSubtype(static_cast<int32_t>(BonusType::TARGET_MAGICAL_DAMAGE_REDUCTION_PENETRATION));
	roundtrip(source, false);
	roundtrip(source, true);
	HasAnotherBonusLimiter limiter(BonusType::HATES_TRAIT, BonusTypeID(BonusType::UNDEAD));
	roundtrip(limiter, false);
	roundtrip(limiter, true);
	limiter.subtype = source.subtype;
	roundtrip(limiter, false);
}
}
