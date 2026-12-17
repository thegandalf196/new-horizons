/*
 * BattleUnitStateCompatibilityTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"

#include "../../lib/battle/Unit.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/serializer/CMemorySerializer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

/// The unit-state receipts every battle packet carries, at the current format:
/// a malformed receipt is refused before any byte is written, whichever of the
/// six carriers holds it, and a well-formed one survives a byte-identical round trip.
namespace battleUnitStateWire
{
enum class Carrier { UNIT, UNITS, HIT, ATTACKER, TARGET, INJURY };
enum class Shape { ABSENT, DEFAULT_VALUE, POPULATED, MALFORMED };
constexpr std::array CARRIERS{Carrier::UNIT, Carrier::UNITS, Carrier::HIT,
	Carrier::ATTACKER, Carrier::TARGET, Carrier::INJURY};
constexpr std::array SHAPES{Shape::ABSENT, Shape::DEFAULT_VALUE, Shape::POPULATED, Shape::MALFORMED};

struct Feature
{
	const char * name;
	const char * malformed; // nullptr means this wire guard does not reject that shape.
};

const std::array<Feature, 13> FEATURES{{
	{"heroicSpirit", "Heroic Spirit receipt must be a boolean"},
	{"overwatch", "Invalid serialized Overwatch round marker"},
	{"veteranCohesion", "Invalid Veteran Cohesion receipt"},
	{"mercenary", nullptr},
	{"training", nullptr},
	{"plague", "Invalid captured Plague propagation limit"},
	{"frozen", "Invalid Frozen application receipt in unit update"},
	{"phantom", nullptr},
	{"battleForm", nullptr},
	{"confusionMarker", "Invalid Confusion boolean metadata"},
	{"confusionHistory", "Invalid Confusion caster or behavior identifier"},
	{"morale", "Morale activation provenance must be a boolean"},
	{"opportunist", "Own lucky attack sequence must be a boolean"}
}};

const char * carrierName(Carrier carrier)
{
	constexpr std::array names{"unit", "units", "hit", "attackAttacker", "attackTarget", "injury"};
	return names.at(static_cast<size_t>(carrier));
}

JsonNode featureData(size_t feature, Shape shape)
{
	JsonNode result;
	if(shape == Shape::ABSENT)
		return result;
	const bool populated = shape == Shape::POPULATED;
	const bool malformed = shape == Shape::MALFORMED;
	auto & state = result["state"];
	state.Struct();
	const auto boolean = [&](const char * name)
	{
		state[name] = malformed ? JsonNode(7) : JsonNode(populated);
	};
	const auto integer = [&](const char * name, int empty, int active)
	{
		state[name] = malformed ? JsonNode("wrong-type") : JsonNode(populated ? active : empty);
	};
	switch(feature)
	{
		case 0: boolean("heroicSpiritRetaliation"); break;
		case 1: integer("battlecraftOverwatchReadyRound", -1, 2); break;
		case 2: boolean("veteranCohesionEarned"); break;
		case 3:
		case 4:
		{
			JsonNode bonus;
			bonus["stacking"] = malformed ? JsonNode(7) : JsonNode(populated
				? (feature == 3 ? "new-horizons:mercenaryCaptain" : "new-horizons:fieldInstructor") : "");
			result["bonuses"].Vector().push_back(bonus);
			break;
		}
		case 5:
		{
			JsonNode marker;
			marker["type"] = JsonNode("COMBAT_EVENT_TRIGGER");
			marker["sourceType"] = JsonNode("SPELL_EFFECT");
			marker["sourceID"] = JsonNode("new-horizons:plague");
			marker["addInfo"]["propagationLimit"] = JsonNode(malformed ? 0 : populated ? 2 : 1);
			result["bonuses"].Vector().push_back(marker);
			break;
		}
		case 6: integer("frozenAppliedRound", -1, 2); break;
		case 7: integer("phantomRoundsRemaining", 3, 4); break;
		case 8: integer("battleFormRoundsRemaining", 0, 2); break;
		case 9:
		case 10:
		{
			battle::ConfusionState confusion;
			if(populated && feature == 9)
				confusion.applyPending(PlayerColor(0), true);
			if(populated && feature == 10)
				confusion.recordResolved(battle::ConfusionBehavior::ATTACK);
			state["confusion"] = confusion.toJson();
			if(malformed && feature == 9)
				state["confusion"]["pending"] = JsonNode("wrong-type");
			if(malformed && feature == 10)
				state["confusion"]["previousResolved"] = JsonNode(99);
			break;
		}
		case 11: boolean("moraleExtraActivation"); state["hadMorale"] = JsonNode(populated); break;
		case 12: boolean("luckyOwnAttackSequence"); break;
		default: throw std::logic_error("Unknown feature fixture");
	}
	return result;
}

UnitChanges change(const JsonNode & data)
{
	UnitChanges result(17, UnitChanges::EOperation::UPDATE);
	result.healthDelta = -5;
	result.data = data;
	return result;
}

BattleStackAttacked hit(const JsonNode & data)
{
	BattleStackAttacked result;
	result.stackAttacked = 17;
	result.attackerID = 23;
	result.damageAmount = 5;
	result.newState = change(data);
	return result;
}

template<typename Function>
auto withCarrier(Carrier carrier, const JsonNode & data, Function function)
{
	switch(carrier)
	{
		case Carrier::UNIT: { auto packet = change(data); return function(packet); }
		case Carrier::UNITS:
		{
			BattleUnitsChanged packet;
			packet.battleID = BattleID(4); packet.changedStacks.push_back(change(data));
			return function(packet);
		}
		case Carrier::HIT: { auto packet = hit(data); return function(packet); }
		case Carrier::ATTACKER:
		case Carrier::TARGET:
		{
			BattleAttack packet;
			packet.battleID = packet.attackerChanges.battleID = BattleID(4);
			if(carrier == Carrier::ATTACKER) packet.attackerChanges.changedStacks.push_back(change(data));
			else packet.bsa.push_back(hit(data));
			return function(packet);
		}
		case Carrier::INJURY:
		{
			StacksInjured packet;
			packet.battleID = BattleID(4); packet.stacks.push_back(hit(data));
			return function(packet);
		}
	}
	throw std::logic_error("Unknown carrier fixture");
}

template<typename Packet>
UnitChanges & selected(Packet & packet, Carrier carrier)
{
	if constexpr(std::is_same_v<Packet, UnitChanges>) return packet;
	else if constexpr(std::is_same_v<Packet, BattleUnitsChanged>) return packet.changedStacks.at(0);
	else if constexpr(std::is_same_v<Packet, BattleStackAttacked>) return packet.newState;
	else if constexpr(std::is_same_v<Packet, StacksInjured>) return packet.stacks.at(0).newState;
	else return carrier == Carrier::ATTACKER ? packet.attackerChanges.changedStacks.at(0) : packet.bsa.at(0).newState;
}

struct Outcome
{
	std::vector<std::byte> bytes;
	std::string error;
};

template<typename Packet>
Outcome encode(Packet & packet, const std::vector<std::byte> & prefix = {})
{
	CMemorySerializer memory(prefix);
	memory.oser.version = ESerializationVersion::CURRENT;
	Outcome result;
	try { memory.oser & packet; }
	catch(const std::runtime_error & error) { result.error = error.what(); }
	result.bytes = memory.extractBuffer();
	return result;
}

/// Gives a receiving packet stale receipts, which reading must clear.
template<typename Packet>
void seedReused(Packet & packet)
{
	if constexpr(std::is_same_v<Packet, BattleStackAttacked>)
	{
		packet.armorerLastStandSide = BattleSide::DEFENDER;
		packet.armorerLastStandEndsActivation = true;
	}
	else if constexpr(std::is_same_v<Packet, BattleAttack>)
	{
		packet.fortuneSide = BattleSide::ATTACKER; packet.fortuneState.emplace();
		packet.relentlessAssaultSide = BattleSide::ATTACKER; packet.relentlessAssaultState.emplace();
		packet.perfectFortuneSide = BattleSide::ATTACKER; packet.perfectFortuneState.emplace();
		packet.luckSerendipitySide = BattleSide::ATTACKER; packet.luckSerendipityState.emplace();
		packet.chainGateTriggered = true;
	}
	else if constexpr(std::is_same_v<Packet, BattleUnitsChanged>)
	{
		packet.rebirthChainConsumption.emplace(); packet.phoenixSparkConsumption.emplace();
	}
}

template<typename Packet>
void expectCleared(const Packet & packet)
{
	if constexpr(std::is_same_v<Packet, BattleStackAttacked>)
	{
		EXPECT_EQ(packet.armorerLastStandSide, BattleSide::NONE);
		EXPECT_FALSE(packet.armorerLastStandEndsActivation);
	}
	else if constexpr(std::is_same_v<Packet, BattleAttack>)
	{
		EXPECT_EQ(packet.fortuneSide, BattleSide::NONE); EXPECT_FALSE(packet.fortuneState);
		EXPECT_EQ(packet.relentlessAssaultSide, BattleSide::NONE); EXPECT_FALSE(packet.relentlessAssaultState);
		EXPECT_EQ(packet.perfectFortuneSide, BattleSide::NONE); EXPECT_FALSE(packet.perfectFortuneState);
		EXPECT_EQ(packet.luckSerendipitySide, BattleSide::NONE); EXPECT_FALSE(packet.luckSerendipityState);
		EXPECT_FALSE(packet.chainGateTriggered);
	}
	else if constexpr(std::is_same_v<Packet, BattleUnitsChanged>)
	{
		EXPECT_FALSE(packet.rebirthChainConsumption); EXPECT_FALSE(packet.phoenixSparkConsumption);
	}
}

/// Reads the bytes into a stale packet and writes them again unchanged.
template<typename Packet>
void roundTrip(Packet & packet, Carrier carrier, const std::vector<std::byte> & bytes)
{
	Packet restored;
	seedReused(restored);
	CMemorySerializer memory(bytes);
	memory.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(memory.iser & restored);
	EXPECT_EQ(selected(restored, carrier).data, selected(packet, carrier).data);
	EXPECT_EQ(selected(restored, carrier).operation, selected(packet, carrier).operation);
	EXPECT_EQ(selected(restored, carrier).id, 17u);
	EXPECT_EQ(selected(restored, carrier).healthDelta, -5);
	expectCleared(restored);
	const auto encoded = encode(restored);
	EXPECT_TRUE(encoded.error.empty()); EXPECT_EQ(encoded.bytes, bytes);
}

/// The packet is refused with this message and leaves the buffer as it found it.
template<typename Packet>
void expectPreflight(const std::string & name, Packet & packet, const char * message)
{
	SCOPED_TRACE(name);
	const std::vector<std::byte> prefix{std::byte{0xab}, std::byte{0x45}};
	const auto empty = encode(packet);
	const auto seeded = encode(packet, prefix);
	EXPECT_EQ(empty.error, message); EXPECT_EQ(seeded.error, message);
	EXPECT_TRUE(empty.bytes.empty()); EXPECT_EQ(seeded.bytes, prefix);
}

constexpr std::array TAILS{"reserve", "veteranDamage", "rebirthHP", "mastery", "lastStand", "rage",
	"preemptive", "casualty", "noQuarter", "rangedFollowUp"};

JsonNode tailData(size_t index)
{
	JsonNode result;
	constexpr std::array fields{"activationMovementBonus", "veteranPhysicalDamageSinceActivation", "",
		"battlecraftWaitMasteryDoubled", "armorerLastStandDefending", "personalBloodrageIncrement",
		"battlecraftPreemptiveStrikeRound", "", "noQuarterMoraleActivationsRemaining", "rangedFollowUpDamagePercent"};
	if(index == 2) result["rebirthOriginalAggregateHP"] = JsonNode(100);
	else if(index == 7)
	{
		JsonNode cohort;
		cohort["count"] = JsonNode(1);
		cohort["provenance"] = JsonNode(static_cast<int>(battle::DamageProvenance::SPELL));
		cohort["temporarilyRestored"] = JsonNode(0);
		result["state"]["health"]["casualtyProvenanceInitialized"] = JsonNode(true);
		result["state"]["health"]["casualtyProvenance"].Vector().push_back(cohort);
	}
	else result["state"][fields.at(index)] = index == 3 || index == 4 ? JsonNode(true) : JsonNode(1);
	return result;
}

/// Writes the unit change's fields by hand, as a forged peer would, so the
/// reader meets the malformed receipt the writer refuses to produce.
void expectReadRefused(const std::string & name, const JsonNode & data, const char * message)
{
	SCOPED_TRACE(name);
	CMemorySerializer memory;
	memory.oser.version = memory.iser.version = ESerializationVersion::CURRENT;
	uint32_t id = 17;
	int64_t healthDelta = -5;
	JsonNode forged = data;
	auto operation = UnitChanges::EOperation::UPDATE;
	memory.oser & id & healthDelta & forged & operation;
	UnitChanges restored;
	std::string error;
	try { memory.iser & restored; }
	catch(const std::runtime_error & caught) { error = caught.what(); }
	EXPECT_EQ(error, message);
}

TEST(BattleUnitStateCompatibilityTest, ThirteenFeaturesAcrossSixRealCarriers)
{
	const std::vector<std::byte> prefix{std::byte{0xa5}, std::byte{0x6b}, std::byte{0x91}};
	for(const auto carrier : CARRIERS)
		for(size_t index = 0; index < FEATURES.size(); ++index)
			for(const auto shape : SHAPES)
			{
				const auto & feature = FEATURES[index];
				SCOPED_TRACE(std::string(carrierName(carrier)) + "/" + feature.name + "/" + std::to_string(static_cast<int>(shape)));
				withCarrier(carrier, featureData(index, shape), [&](auto & packet)
				{
					const auto result = encode(packet);
					const auto seeded = encode(packet, prefix);
					const bool malformed = shape == Shape::MALFORMED && feature.malformed;
					EXPECT_EQ(result.error, malformed ? feature.malformed : ""); EXPECT_EQ(seeded.error, result.error);
					if(malformed)
					{
						EXPECT_TRUE(result.bytes.empty()); EXPECT_EQ(seeded.bytes, prefix);
					}
					else if(result.error.empty())
					{
						auto expectedBytes = prefix; expectedBytes.insert(expectedBytes.end(), result.bytes.begin(), result.bytes.end());
						EXPECT_EQ(seeded.bytes, expectedBytes);
						EXPECT_EQ(encode(packet).bytes, result.bytes);
						roundTrip(packet, carrier, result.bytes);
					}
					return 0;
				});
			}
}

TEST(BattleUnitStateCompatibilityTest, MultipleRowsAndAttackContainersRefuseALaterMalformedRow)
{
	const auto frozen = featureData(6, Shape::MALFORMED);
	BattleUnitsChanged units;
	units.battleID = BattleID(4);
	units.changedStacks = {change(JsonNode()), change(frozen)};
	expectPreflight("units/second-row", units, FEATURES[6].malformed);
	BattleAttack attack;
	attack.battleID = attack.attackerChanges.battleID = BattleID(4);
	attack.bsa = {hit(JsonNode()), hit(frozen)};
	expectPreflight("attack/second-target", attack, FEATURES[6].malformed);
	StacksInjured injury;
	injury.battleID = BattleID(4); injury.stacks = attack.bsa;
	expectPreflight("injury/second-hit", injury, FEATURES[6].malformed);
}

TEST(BattleUnitStateCompatibilityTest, RangeEnumIdentityAndProvenanceNegativesUseExistingStrictParsers)
{
	struct Invalid { std::string name; JsonNode data; const char * message; };
	std::vector<Invalid> invalid;
	for(const auto feature : {size_t(1), size_t(6)})
		for(const auto value : {int64_t(-2), int64_t(std::numeric_limits<int32_t>::max()) + 1})
		{
			auto data = featureData(feature, Shape::DEFAULT_VALUE);
			data["state"][feature == 1 ? "battlecraftOverwatchReadyRound" : "frozenAppliedRound"] = JsonNode(value);
			invalid.push_back({std::string(FEATURES[feature].name) + "/" + std::to_string(value), data, FEATURES[feature].malformed});
		}
	auto data = featureData(0, Shape::DEFAULT_VALUE);
	data["state"]["heroicSpiritMoralePending"] = JsonNode(true);
	invalid.push_back({"heroic/unearned-pending", data, "Pending Heroic Spirit Morale requires its retaliation receipt"});
	data = featureData(11, Shape::POPULATED);
	data["state"]["hadMorale"] = JsonNode(false);
	invalid.push_back({"morale/unearned", data, "Morale activation provenance requires its earned receipt"});
	data = featureData(9, Shape::POPULATED);
	data["state"]["confusion"]["pendingCaster"] = JsonNode(PlayerColor::CANNOT_DETERMINE.getNum());
	invalid.push_back({"confusion/caster", data, "Invalid Confusion pending caster provenance"});
	data = featureData(10, Shape::DEFAULT_VALUE);
	data["state"]["confusion"]["unexpected"] = JsonNode(true);
	invalid.push_back({"confusion/unknown-key", data, "Unknown Confusion state metadata"});
	data = featureData(5, Shape::POPULATED);
	data["bonuses"].Vector().at(0)["addInfo"]["propagationLimit"] = JsonNode(1.5);
	invalid.push_back({"plague/fraction", data, "Invalid captured Plague propagation limit"});
	for(const auto carrier : CARRIERS)
		for(const auto & item : invalid)
			withCarrier(carrier, item.data, [&](auto & packet)
			{
				expectPreflight(std::string(carrierName(carrier)) + "/" + item.name, packet, item.message);
			});
}

TEST(BattleUnitStateCompatibilityTest, CurrentTailsRoundTripAcrossAllCarriers)
{
	for(const auto carrier : CARRIERS)
		for(size_t i = 0; i < TAILS.size(); ++i)
			withCarrier(carrier, tailData(i), [&](auto & packet)
			{
				SCOPED_TRACE(std::string(carrierName(carrier)) + "/" + TAILS[i]);
				const auto result = encode(packet);
				EXPECT_TRUE(result.error.empty()); EXPECT_FALSE(result.bytes.empty());
				if(result.error.empty()) roundTrip(packet, carrier, result.bytes);
				return 0;
			});
}
/// One malformed receipt for each typed parser UnitChanges::validateReceiptShapes()
/// runs, refused by every carrier before its first byte and by the reader after
/// it. The Arcane Ward parser accepts any shape, so it has no row.
TEST(BattleUnitStateCompatibilityTest, EveryReceiptParserRefusesItsMalformedShapeOnBothSides)
{
	struct Malformed { const char * key; JsonNode value; const char * message; };
	JsonNode notAList;
	notAList["casualtyProvenance"] = JsonNode("not-a-list");
	const std::vector<Malformed> rows{
		{"demonicGateOpened", JsonNode(7), "Demonic Gate use must be a boolean"},
		{"moraleExtraActivation", JsonNode(7), "Morale activation provenance must be a boolean"},
		{"petrifyingBloodRound", JsonNode(-2), "Invalid Petrifying Blood round receipt"},
		{"veteranCohesionEarned", JsonNode(7), "Invalid Veteran Cohesion receipt"},
		{"tentTonicArmed", JsonNode(7), "Invalid Tent tonic activation state"},
		{"cartIgnitionArmed", JsonNode(7), "Invalid Hellforge ignition armed flag"},
		{"health", notAList, "Invalid Eternal Servitude cohorts"},
		{"heroicSpiritRetaliation", JsonNode(7), "Heroic Spirit receipt must be a boolean"},
		{"aerialRetaliationRound", JsonNode(-2), "Invalid Aerial Supremacy round marker"},
		{"battlecraftOverwatchReadyRound", JsonNode("wrong-type"), "Invalid serialized Overwatch round marker"},
		{nullptr, JsonNode(), "Invalid captured Plague propagation limit"},
		{"redemptionShieldFractionalHP", JsonNode(20000), "Invalid Redemption fractional HP"}};
	for(const auto & row : rows)
	{
		JsonNode data;
		if(row.key)
			data["state"][row.key] = row.value;
		else
			data = featureData(5, Shape::MALFORMED);
		const std::string name = row.key ? row.key : "plague";
		for(const auto carrier : CARRIERS)
			withCarrier(carrier, data, [&](auto & packet)
			{
				expectPreflight(std::string(carrierName(carrier)) + "/" + name, packet, row.message);
			});
		expectReadRefused(name, data, row.message);
	}
}
}
