/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "HistoricalCapabilityRules.h"
#include "../../lib/entities/hero/NewHorizonsFactionEquipmentShop.h"
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/nativeRules/CompiledCapabilityRules.h"
#include "../../lib/nativeRules/CapturedRuleRef.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/ESerializationVersion.h"

namespace
{
JsonNode currentEquipmentRules() { return JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")); }
using WorldEquipment = nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::WorldCapability>;
}

TEST(NewHorizonsFactionEquipmentShop, NineLocalOffersKeepBallistaAndDiscountOnlyFavouredCarts)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = currentEquipmentRules();
	const nativeRules::CompiledCapabilityRules compiled(rules, nativeRules::CapabilityContext::World);
	for(const auto & [key, row] : rules["warMachineShop"]["inventoryByFaction"].Struct())
	{
		const FactionID faction(FactionID::decode(key));
		const auto raw = newHorizonsHeroes::capabilityWarMachineShopInventory(rules, faction);
		ASSERT_EQ(raw.size(), 3);
		EXPECT_EQ(compiled.warMachineShopInventory(faction), raw);
		EXPECT_EQ(raw.front(), ArtifactID::BALLISTA);
		for(size_t i = 1; i < raw.size(); ++i)
		{
			const auto * item = raw[i].toArtifact();
			ASSERT_NE(item, nullptr);
			EXPECT_EQ(item->manufacturingFaction(), faction);
			const int ordinary = i == 1 ? 3000 : 750;
			// Academy, Inferno and Stronghold favour the Cart: 75% of 3,000 to the nearest 50 Gold.
			// Favoured Tent factions keep the ordinary Tent price.
			const bool favouredCart = i == 1 && (key == "core:tower" || key == "core:inferno" || key == "core:stronghold");
			const int expected = favouredCart ? 2250 : ordinary;
			EXPECT_EQ(item->getPrice(), ordinary);
			EXPECT_EQ(compiled.warMachineShopPrice(faction, raw[i], ordinary), expected) << key;
			EXPECT_EQ(newHorizonsHeroes::capabilityWarMachineShopPrice(rules, faction, raw[i], ordinary), expected) << key;
		}
	}
}

TEST(NewHorizonsFactionEquipmentShop, AbsentCapturePreservesOriginalShopAndDiscounts)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto old = historicalCapabilityRulesV4();
	const FactionID castle(FactionID::decode("core:castle"));
	EXPECT_FALSE(newHorizonsHeroes::requiresFactionEquipmentFormat(old));
	const auto raw = newHorizonsHeroes::capabilityWarMachineShopInventory(old, castle);
	EXPECT_EQ(raw, (std::vector<ArtifactID>{ArtifactID::BALLISTA, ArtifactID::AMMO_CART, ArtifactID::FIRST_AID_TENT}));
	const nativeRules::CompiledCapabilityRules compiled(old, nativeRules::CapabilityContext::World);
	EXPECT_EQ(compiled.warMachineShopInventory(castle), raw);
	EXPECT_EQ(compiled.warMachineShopPrice(castle, ArtifactID::BALLISTA, 2500), 1900);
	EXPECT_EQ(newHorizonsHeroes::capabilityWarMachineShopPrice(currentEquipmentRules(), castle, ArtifactID::BALLISTA, 2500), 1900);
}

TEST(NewHorizonsFactionEquipmentShop, MalformedAndForeignLocalVariantsAreRejected)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto rules = currentEquipmentRules();
	auto bad = rules;
	bad["warMachineShop"]["inventoryByFaction"]["core:castle"] = rules["warMachineShop"]["inventoryByFaction"]["core:inferno"];
	EXPECT_THROW(newHorizonsHeroes::validateCapabilityRules(bad, false), std::runtime_error);
	bad = rules;
	bad["warMachineShop"]["inventoryByFaction"].Struct().erase("core:castle");
	EXPECT_THROW(newHorizonsHeroes::validateCapabilityRules(bad, false), std::runtime_error);
	bad = rules;
	bad["warMachineShop"]["inventoryByFaction"] = JsonNode();
	bad["warMachineShop"]["inventoryByFaction"].Vector();
	EXPECT_TRUE(newHorizonsHeroes::requiresFactionEquipmentFormat(bad));
	EXPECT_THROW(newHorizonsHeroes::validateCapabilityRules(bad, false), std::runtime_error);
}

TEST(NewHorizonsFactionEquipmentShop, CurrentCaptureRoundTripsAndOlderWriterFailsBeforeOutput)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	WorldEquipment current(currentEquipmentRules());
	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	EXPECT_THROW(older.oser & current, std::runtime_error);
	EXPECT_TRUE(older.extractBuffer().empty());
	nativeRules::CapturedRulePool pool;
	pool.intern(nativeRules::CapturedRuleKind::WorldCapability, current.document());
	CMemorySerializer oldPool;
	oldPool.oser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	EXPECT_THROW(oldPool.oser & pool, std::runtime_error);
	EXPECT_TRUE(oldPool.extractBuffer().empty());

	CMemorySerializer saved;
	saved.oser & current;
	WorldEquipment restored;
	saved.iser & restored;
	EXPECT_TRUE(nativeRules::equalCapturedDocuments(current.document(), restored.document()));
	EXPECT_EQ(restored.owner()->capabilities()->warMachineShopInventory(FactionID(FactionID::decode("core:conflux"))),
		current.owner()->capabilities()->warMachineShopInventory(FactionID(FactionID::decode("core:conflux"))));
}

TEST(NewHorizonsFactionEquipmentShop, ForgedOlderReadLeavesExistingReferenceAndPoolUntouched)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto old = historicalCapabilityRulesV4();
	WorldEquipment decoded(old);
	CMemorySerializer forged;
	forged.iser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	forged.oser & false & currentEquipmentRules();
	EXPECT_THROW(forged.iser & decoded, std::runtime_error);
	EXPECT_TRUE(nativeRules::equalCapturedDocuments(decoded.document(), old));
	nativeRules::CapturedRulePool pool;
	pool.intern(nativeRules::CapturedRuleKind::WorldCapability, old);
	CMemorySerializer wire;
	wire.iser.version = ESerializationVersion::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	wire.oser & int64_t{1} & int64_t{static_cast<int64_t>(nativeRules::CapturedRuleKind::WorldCapability)}
		& currentEquipmentRules() & int64_t{0};
	EXPECT_THROW(wire.iser & pool, std::runtime_error);
	EXPECT_EQ(pool.documentCount(), 1u);
}

TEST(NewHorizonsFactionEquipmentShop, EmbalmerAndRosterMarkersClaimEquipmentFormatEvenWhenMalformed)
{
	for(const auto * marker : {"embalmer", "defaultHeroRosterReplacements"})
	{
		JsonNode rules;
		rules["revisedSpecialties"][marker] = JsonNode();
		EXPECT_TRUE(newHorizonsHeroes::requiresFactionEquipmentFormat(rules));
		EXPECT_THROW(newHorizonsHeroes::validateFactionEquipmentSerialization(rules, false), std::runtime_error);
		EXPECT_NO_THROW(newHorizonsHeroes::validateFactionEquipmentSerialization(rules, true));
		JsonNode start;
		start["heroes"]["newHorizons"] = rules;
		EXPECT_TRUE(newHorizonsHeroes::requiresFactionEquipmentFormat(start));
	}
}
