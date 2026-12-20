/* Part of VCMI / New Horizons. GPL v2.0 or later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CFaction.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/json/JsonBonus.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/modding/ModScope.h"

TEST(TownStructureBonusIdentifierTest, RampartTavernRoundTripsThroughEffectReceiptBonusJson)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto * rampart = FactionID::RAMPART.toFaction();
	const auto & tavern = *rampart->town->buildings.at(BuildingID::TAVERN);
	const auto id = tavern.getUniqueTypeID();
	ASSERT_EQ(id.getNum(), 0x10005);
	// EffectPacketRecorder snapshots every visible bonus here when a timed spell lands.
	const Bonus morale(BonusDuration::PERMANENT, BonusType::MORALE, BonusSource::TOWN_STRUCTURE, 1, id);
	auto receipt = morale.toJsonNode();
	EXPECT_EQ(receipt["sourceType"].String(), "TOWN_STRUCTURE");
	EXPECT_EQ(receipt["sourceID"].String(), rampart->getJsonKey() + "/" + tavern.getJsonKey());
	EXPECT_EQ(BuildingTypeUniqueID::decode(receipt["sourceID"].String()), id.getNum());
	// Source metadata is supplied by the JSON loader, independently of the serialized document.
	// The ordinary bonus type resolver also needs this scope to look up "MORALE".
	receipt.setModScope(ModScope::scopeGame());
	const auto parsed = JsonUtils::parseBonus(receipt);
	ASSERT_TRUE(parsed);
	EXPECT_EQ(parsed->sid, BonusSourceID(id));

	const auto other = BuildingTypeUniqueID(FactionID::CASTLE, BuildingID::TAVERN);
	EXPECT_NE(BuildingTypeUniqueID::encode(other.getNum()), receipt["sourceID"].String());
}

TEST(TownStructureBonusIdentifierTest, ContentMayNameAFactionAndItsBuildingBeforeRegistration)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto * rampart = FactionID::RAMPART.toFaction();
	const BuildingTypeUniqueID expected(FactionID::RAMPART, BuildingID::TAVERN);
	auto receipt = Bonus(BonusDuration::PERMANENT, BonusType::MORALE, BonusSource::TOWN_STRUCTURE, 1, expected).toJsonNode();
	receipt["sourceID"].String() = "lateFaction/lateBuilding";
	receipt.setModScope(ModScope::scopeBuiltin());
	// Both reads must survive the parsing frame and keep the owning mod's lookup scope.
	struct DeferredRegistry
	{
		std::unique_ptr<CIdentifierStorage> previous = std::move(LIBRARY->identifiersHandler);
		DeferredRegistry() { LIBRARY->identifiersHandler = std::make_unique<CIdentifierStorage>(); }
		~DeferredRegistry() { LIBRARY->identifiersHandler = std::move(previous); }
	} registry;
	const auto restored = JsonUtils::parseBonus(receipt);
	ASSERT_TRUE(restored);
	EXPECT_NE(restored->sid, BonusSourceID(expected));
	LIBRARY->identifiersHandler->registerObject(ModScope::scopeBuiltin(), "bonus", "MORALE", static_cast<int32_t>(BonusType::MORALE));
	LIBRARY->identifiersHandler->registerObject(ModScope::scopeBuiltin(), "faction", "lateFaction", FactionID::RAMPART.getNum());
	LIBRARY->identifiersHandler->registerObject(ModScope::scopeBuiltin(), "building." + rampart->getJsonKey(),
		"lateBuilding", BuildingID(BuildingID::TAVERN).getNum());
	LIBRARY->identifiersHandler->finalize();
	EXPECT_EQ(restored->sid, BonusSourceID(expected));
}

TEST(TownStructureBonusIdentifierTest, EmptyAndUnregisteredDiagnosticIdentifiersAreSafe)
{
	EXPECT_TRUE(BuildingTypeUniqueID::encode(-1).empty());
	EXPECT_EQ(BuildingTypeUniqueID::decode(""), -1);
	EXPECT_EQ(BuildingTypeUniqueID::decode("#unresolved"), -1);
	const int32_t unknown = 0x7fffffff;
	const auto text = BuildingTypeUniqueID::encode(unknown);
	EXPECT_EQ(text, "#2147483647");
	EXPECT_EQ(BuildingTypeUniqueID::decode(text), unknown);
}
