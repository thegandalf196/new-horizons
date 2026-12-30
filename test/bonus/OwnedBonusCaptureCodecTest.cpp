/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/bonuses/OwnedBonusCaptureCodec.h"
#include "../../lib/bonuses/OwnedBonusPayloads.h"
#include "../../lib/bonuses/OwnedRecipientBonusGraph.h"
#include "../../lib/battle/NewHorizonsCreatureBurn.h"
#include "../../lib/entities/hero/NewHorizonsSpecialtySerialization.h"
#include "../../lib/bonuses/BonusParameters.h"
#include "../../lib/bonuses/Propagators.h"
#include "../../lib/bonuses/Updaters.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../ActivatedOrdinarySpecialties.h"

namespace ownedBonusCaptureCodecTest
{

namespace
{
using Version = ESerializationVersion;
auto capabilities(Version version)
{
	CMemorySerializer codec; codec.oser.version = version;
	return newHorizonsHeroes::SpecialtySerializationContext::fromHandler(codec.oser);
}
JsonNode captured(bool extended)
{
	JsonNode result; result["additionalSpecialties"]["version"].Integer() = 1;
	auto & policy = result["additionalSpecialties"]["ordinaryCreatureSpecialties"];
	policy["version"].Integer() = policy["marshSharpshooter"].Integer() = 1;
	for(const auto * key : {"retaliationDamagePercent", "maximumHealthPercent", "resistanceAuraPoints"}) policy[key].Integer() = 0;
	if(extended) policy["cinderReprisalDamagePercent"].Integer() = 0; // Presence incl0 requires the exact reserved capability.
	return result;
}
std::shared_ptr<Bonus> burn()
{
	const auto hero = HeroTypeID(HeroTypeID::decode("core:rashka"));
	return std::make_shared<Bonus>(newHorizonsCreatureBurn::marker(hero, 1, 7));
}
struct WithoutLibrary
{
	GameLibrary * saved = LIBRARY;
	WithoutLibrary() { LIBRARY = nullptr; }
	~WithoutLibrary() { LIBRARY = saved; }
};
}
TEST(OwnedBonusCaptureCodecTest, Explicit1153CloneAdmitsCanonicalBurnWithoutChangingDefaultPersistence)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto codec = OwnedBonusCaptureCodec::fromCapturedSpecialties(captured(true), capabilities(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES));
	ASSERT_EQ(codec.version(), Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES);
	auto marker = burn();
	if(Version::CURRENT < Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES)
		EXPECT_THROW(ownedBonusPayloads::copy({marker}), std::runtime_error);
	auto copy = ownedBonusPayloads::copy({marker, marker}, codec);
	ASSERT_EQ(copy->roots().size(), 2u); EXPECT_EQ(copy->roots()[0], copy->roots()[1]); EXPECT_NE(copy->roots()[0], marker);
	EXPECT_EQ(copy->roots()[0]->val, 7);
	CMemorySerializer ordinary;
	EXPECT_EQ(ordinary.oser.version, Version::CURRENT); EXPECT_EQ(ordinary.iser.version, Version::CURRENT);
	if(Version::CURRENT < Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES)
	{
		EXPECT_THROW(ordinary.oser & *marker, std::runtime_error);
		EXPECT_TRUE(ordinary.extractBuffer().empty()); // Existing direct writer rejects before its first field.
	}
}
TEST(OwnedBonusCaptureCodecTest, UnknownPartialOrIncompatibleCapturedCapabilitiesRejectBeforeClone)
{
	newHorizonsHeroes::SpecialtySerializationContext unknown;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(captured(false), unknown), std::invalid_argument);
	unknown.extendedOrdinarySpecialties = true;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(captured(false), unknown), std::invalid_argument);
	const auto current = OwnedBonusCaptureCodec::fromCapturedSpecialties(captured(false), capabilities(Version::CURRENT));
	EXPECT_EQ(current.version(), OwnedBonusCaptureCodec::current().version());
	if(Version::CURRENT < Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES)
		EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(captured(true), capabilities(Version::CURRENT)), std::runtime_error);
	auto malformed = captured(true); malformed["additionalSpecialties"]["ordinaryCreatureSpecialties"]["cinderReprisalDamagePercent"].Integer() = -1;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(malformed, capabilities(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES)), std::runtime_error);
}
TEST(OwnedBonusCaptureCodecTest, ExplicitGraphOwns1153RawMarkerAndQueriesAfterLibraryIsAbsent)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto codec = OwnedBonusCaptureCodec::fromCapturedSpecialties(captured(true), capabilities(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES));
	auto marker = burn();
	OwnedRecipientBonusGraph::NodeInput input; input.local = {marker};
	auto graph = OwnedRecipientBonusGraph::fromOwnedInputs({input}, 0, {}, codec);
	marker.reset();
	WithoutLibrary absent;
	const auto result = graph->query(Selector::type()(BonusType::NONE));
	ASSERT_EQ(result.size(), 1u); EXPECT_EQ(result.front()->val, 7);
}



TEST(OwnedBonusCaptureCodecTest, GovernorEpochsKeepEquipmentProfileAndRejectUnknownOrMismatchedSources)
{
	const auto equipment = Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT;
	const auto equipmentCapabilities = capabilities(equipment);
	const auto olderCapabilities = capabilities(Version::NEW_HORIZONS_CONFLUX_SPECIALTIES);
	for(const auto epoch : {Version::NEW_HORIZONS_GOVERNOR_RESEARCH,
		Version::NEW_HORIZONS_GOVERNORS, Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS,
		Version::NEW_HORIZONS_FIRST_TAVERN_HIRE, Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS,
		Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES, Version::NEW_HORIZONS_LEADERSHIP_BYPASS,
		Version::NEW_HORIZONS_LEADERSHIP_MODES, Version::NEW_HORIZONS_GOVERNORS_OPTION,
		Version::NEW_HORIZONS_DAYS_MARCH_OPTION, Version::NEW_HORIZONS_CARAVANS_OPTION,
		Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION,
		Version::NEW_HORIZONS_SECRET_TUNNEL,
		Version::NEW_HORIZONS_ELEMENTAL_NEXUS,
		Version::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS,
		Version::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS,
		Version::NEW_HORIZONS_STANDING_CART_EFFECTS,
		Version::NEW_HORIZONS_HOUSE_OF_WISDOM_REFRESH,
		Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS,
		Version::NEW_HORIZONS_TENT_ACTIONS,
		Version::NEW_HORIZONS_ELEMENTAL_TIDES,
		Version::NEW_HORIZONS_ON_HIT_CART_EFFECTS,
		Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS,
		Version::NEW_HORIZONS_REINFORCED_MACHINES})
	{
		SCOPED_TRACE(static_cast<int>(epoch));
		EXPECT_EQ(capabilities(epoch), equipmentCapabilities);
		EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, capabilities(epoch)).version(), equipment);
		EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, olderCapabilities), std::invalid_argument);
	}
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(
		static_cast<Version>(static_cast<int>(Version::CURRENT) + 1), equipmentCapabilities), std::invalid_argument);
}

TEST(OwnedBonusCaptureCodecTest, ResistanceEpochRequiresItsOwnNamedProfile)
{
	const auto epoch = Version::NEW_HORIZONS_RESISTANCE;
	const auto previous = Version::NEW_HORIZONS_REINFORCED_MACHINES;
	const auto current = capabilities(epoch);
	ASSERT_TRUE(current.resistanceBonuses);
	ASSERT_FALSE(capabilities(previous).resistanceBonuses);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, current).version(), epoch);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceCapabilities(current).version(), epoch);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, capabilities(previous)), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(previous, current), std::invalid_argument);
	const auto resistance = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::RESISTANCE,
		BonusSource::OTHER, 2500, BonusSourceID());
	EXPECT_NO_THROW(ownedBonusPayloads::copy({resistance}, OwnedBonusCaptureCodec::fromSourceEpoch(epoch, current)));
	EXPECT_NO_THROW(ownedBonusPayloads::copy({resistance}));
}

TEST(OwnedBonusCaptureCodecTest, MagicShotAndGroundingEpochRequiresItsOwnNamedProfile)
{
	const auto epoch = Version::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING;
	const auto previous = Version::NEW_HORIZONS_RESISTANCE;
	const auto current = capabilities(epoch);
	ASSERT_TRUE(current.magicShotAndGrounding);
	ASSERT_TRUE(current.resistanceBonuses);
	ASSERT_FALSE(capabilities(previous).magicShotAndGrounding);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, current).version(), epoch);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceCapabilities(current).version(), epoch);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, capabilities(previous)), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(previous, current), std::invalid_argument);
	for(const auto type : {BonusType::MAGIC_SHOT, BonusType::SPELL_GROUNDING})
	{
		const auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, 2, BonusSourceID());
		EXPECT_NO_THROW(ownedBonusPayloads::copy({bonus}));
	}
}

TEST(OwnedBonusCaptureCodecTest, ItemEffectEpochRequiresItsOwnNamedProfile)
{
	const auto epoch = Version::NEW_HORIZONS_ITEM_EFFECTS;
	const auto previous = Version::NEW_HORIZONS_OUTFITS;
	ASSERT_TRUE(capabilities(epoch).itemEffectBonuses);
	ASSERT_FALSE(capabilities(previous).itemEffectBonuses);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, capabilities(epoch)).version(), epoch);
	EXPECT_EQ(OwnedBonusCaptureCodec::current().version(), epoch);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(previous, capabilities(previous)).version(),
		Version::NEW_HORIZONS_HAZARDOUS_BEASTS);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, capabilities(previous)), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(previous, capabilities(epoch)), std::invalid_argument);
	for(const auto type : {BonusType::SCHOOL_SPELL_POWER, BonusType::HATES_FACTION, BonusType::ENEMY_FIRST_SPELL_COST})
	{
		const auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, 10, BonusSourceID());
		EXPECT_NO_THROW(ownedBonusPayloads::copy({bonus}));
		EXPECT_THROW(ownedBonusPayloads::copy({bonus}, OwnedBonusCaptureCodec::fromSourceEpoch(previous,
			capabilities(previous))), std::runtime_error);
	}
}

TEST(OwnedBonusCaptureCodecTest, HazardousBeastsEpochRequiresItsOwnNamedProfile)
{
	const auto epoch = Version::NEW_HORIZONS_HAZARDOUS_BEASTS;
	const auto previous = Version::NEW_HORIZONS_OPPORTUNITY_ATTACK;
	const auto current = capabilities(epoch);
	ASSERT_TRUE(current.hazardousBeastsBonuses);
	ASSERT_TRUE(current.magicShotAndGrounding);
	ASSERT_FALSE(capabilities(previous).hazardousBeastsBonuses);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, current).version(), epoch);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceCapabilities(current).version(), epoch);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(previous, capabilities(previous)).version(),
		Version::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, capabilities(previous)), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(previous, current), std::invalid_argument);
	for(const auto type : {BonusType::BEAST_ABILITY, BonusType::IGNORES_OPPORTUNITY_ATTACKS})
	{
		const auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, 100, BonusSourceID());
		EXPECT_NO_THROW(ownedBonusPayloads::copy({bonus}));
		EXPECT_THROW(ownedBonusPayloads::copy({bonus}, OwnedBonusCaptureCodec::fromSourceEpoch(previous,
			capabilities(previous))), std::runtime_error);
	}
}

TEST(OwnedBonusCaptureCodecTest, NecropolisStateUsesExistingBonusProfileWithoutChangingFamilyAdmission)
{
	const auto epoch = Version::NEW_HORIZONS_NECROPOLIS_SPECIALTIES;
	const auto stateProfile = capabilities(epoch);
	ASSERT_TRUE(stateProfile.necropolisSpecialties);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, stateProfile).version(),
		Version::NEW_HORIZONS_CONSECRATED_ARMS);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceCapabilities(stateProfile).version(),
		Version::NEW_HORIZONS_CONSECRATED_ARMS);
	auto incomplete = stateProfile;
	incomplete.extendedOrdinarySpecialties = false;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceCapabilities(incomplete), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(static_cast<Version>(static_cast<int>(Version::CURRENT) + 1), stateProfile), std::invalid_argument);
	JsonNode necropolis;
	necropolis["revisedSpecialties"]["version"].Integer() = 1;
	necropolis["revisedSpecialties"]["residualLife"]["damagePerBuffer"].Integer() = 50;
	necropolis["revisedSpecialties"]["residualLife"]["damagePerBufferReductionPerLevel"].Integer() = 1;
	necropolis["revisedSpecialties"]["residualLife"]["minimumDamagePerBuffer"].Integer() = 25;
	necropolis["revisedSpecialties"]["residualLife"]["maximumPerCombat"].Integer() = 20;
	EXPECT_NO_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(necropolis, stateProfile));
	EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(necropolis,
		capabilities(Version::NEW_HORIZONS_CONSECRATED_ARMS)), std::runtime_error);
}

TEST(OwnedBonusCaptureCodecTest, DungeonStateAndRefundsKeepTheExistingBonusProfile)
{
	const auto epoch = Version::NEW_HORIZONS_DUNGEON_SPECIALTIES;
	const auto stateProfile = capabilities(epoch);
	ASSERT_TRUE(stateProfile.dungeonSpecialties);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, stateProfile).version(),
		Version::NEW_HORIZONS_CONSECRATED_ARMS);
	JsonNode dungeon;
	dungeon["revisedSpecialties"]["version"].Integer() = 1;
	dungeon["revisedSpecialties"]["ironAndShadow"]["damagePercent"].Integer() = 10;
	dungeon["revisedSpecialties"]["ironAndShadow"]["damagePercentPerLevel"].Integer() = 1;
	dungeon["revisedSpecialties"]["ironAndShadow"]["maximumDamagePercent"].Integer() = 30;
	EXPECT_NO_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(dungeon, stateProfile));
	EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(dungeon,
		capabilities(Version::NEW_HORIZONS_NECROPOLIS_SPECIALTIES)), std::runtime_error);
}

TEST(OwnedBonusCaptureCodecTest, FactionBonusEpochTracksFractionalPremiumRepresentation)
{
	for(const auto epoch : {Version::NEW_HORIZONS_NECROPOLIS_SPECIALTIES, Version::NEW_HORIZONS_DUNGEON_SPECIALTIES})
		EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, capabilities(epoch)).version(),
			Version::NEW_HORIZONS_CONSECRATED_ARMS);
	const auto premium = Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES;
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(premium, capabilities(premium)).version(), premium);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(premium, capabilities(Version::NEW_HORIZONS_DUNGEON_SPECIALTIES)), std::invalid_argument);
}

TEST(OwnedBonusCaptureCodecTest, LeadershipEfficiencyEpochRequiresItsCompleteNamedProfile)
{
	const auto epoch = Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY;
	const auto current = capabilities(epoch);
	EXPECT_TRUE(current.leadershipEfficiency);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, current).version(), epoch);
	const auto previous = capabilities(Version::NEW_HORIZONS_COMMAND_AUTHORITY);
	EXPECT_FALSE(previous.leadershipEfficiency);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, previous), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_COMMAND_AUTHORITY, current), std::invalid_argument);
	auto partial = current;
	partial.commandAuthority = false;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceCapabilities(partial), std::invalid_argument);
}

TEST(OwnedBonusCaptureCodecTest, WireEpochAndNamedBonusProfileMustBothMatch)
{
	const auto ordinary = capabilities(Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES);
	const auto extended = capabilities(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES, extended), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES, ordinary), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY, ordinary), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION, extended), std::invalid_argument);
	auto partial = extended; partial.extendedOrdinarySpecialties = false; partial.adjacencyFilters = false;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY, partial), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NONE, ordinary), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_ORDINARY_MACHINE_SPECIALTIES, ordinary), std::invalid_argument);
}

TEST(OwnedBonusCaptureCodecTest, IdenticalBonusMaskDoesNotAuthorizeAnUnknownWireEpoch)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto unknown = static_cast<Version>(static_cast<int32_t>(Version::CURRENT) + 1);
	const auto mask = capabilities(unknown);
	EXPECT_EQ(mask, capabilities(Version::CURRENT));
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceCapabilities(mask).version(), OwnedBonusCaptureCodec::current().version());
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(unknown, mask), std::invalid_argument);
}

TEST(OwnedBonusCaptureCodecTest, OptionalQuickStudySourceUsesExistingBonusCloneRepresentation)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto mask = capabilities(Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY);
	const auto codec = OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY, mask);
	EXPECT_EQ(codec.version(), Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromCapturedSpecialties(captured(true), mask).version(),
		Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES);
	auto raw = burn(); const auto copy = ownedBonusPayloads::copy({raw, raw}, codec);
	ASSERT_EQ(copy->roots().size(), 2u);
	EXPECT_EQ(copy->roots()[0], copy->roots()[1]); EXPECT_NE(copy->roots()[0], raw);
	EXPECT_EQ(copy->roots()[0]->val, 7);
}


TEST(OwnedBonusCaptureCodecTest, QuickStudyProfileDoesNotSynthesizeExtendedSpecialtyCaptures)
{
	const auto optional = capabilities(Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY);
	ASSERT_TRUE(optional.extendedOrdinarySpecialties); // Representation support, not captured activation.
	auto absent = captured(false); const auto before = absent;
	const auto codec = OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY, optional);
	EXPECT_EQ(codec.version(), Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromCapturedSpecialties(absent, optional).version(), codec.version());
	EXPECT_EQ(absent, before);
	EXPECT_FALSE(absent["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().contains("cinderReprisalDamagePercent"));
	const auto partial = captured(true); // A single explicit optional coefficient is canonical too.
	EXPECT_EQ(OwnedBonusCaptureCodec::fromCapturedSpecialties(partial, optional).version(), codec.version());
	EXPECT_EQ(partial["additionalSpecialties"]["ordinaryCreatureSpecialties"]["cinderReprisalDamagePercent"].Integer(), 0);
}

TEST(OwnedBonusCaptureCodecTest, Passive1155EpochCannotUseHistorical1153Or1154Capabilities)
{
	const auto passive = capabilities(Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS);
	const auto extended = capabilities(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES);
	const auto optional = capabilities(Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY);
	EXPECT_NE(passive, extended);
	EXPECT_NE(passive, optional);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES, passive), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY, passive), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS, extended), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS, optional), std::invalid_argument);
}

TEST(OwnedBonusCaptureCodecTest, Revision1156SourceUses1155BonusOnlyProfileAndDefaultCloneWithoutChangingWriter)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto revised = capabilities(Version::NEW_HORIZONS_FACTION_SKILL_REVISIONS);
	const auto passive = capabilities(Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS);
	ASSERT_EQ(revised, passive);
	const auto codec = OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_FACTION_SKILL_REVISIONS, revised);
	EXPECT_EQ(codec.version(), Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS);
	EXPECT_EQ(OwnedBonusCaptureCodec::current().version(), Version::NEW_HORIZONS_ITEM_EFFECTS);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_FACTION_SKILL_REVISIONS,
		capabilities(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES)), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_FACTION_SKILL_REVISIONS,
		capabilities(Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES)), std::invalid_argument);
	auto marker = burn();
	ASSERT_TRUE(newHorizonsCreatureBurn::isBurn(marker.get()));
	auto owned = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::LUCK,
		BonusSource::OTHER, 2, BonusSourceID());
	owned->bonusOwner = PlayerColor(1);
	const auto copied = ownedBonusPayloads::copy({marker, marker, owned});
	ASSERT_EQ(copied->roots().size(), 3u);
	EXPECT_EQ(copied->roots()[0], copied->roots()[1]);
	EXPECT_NE(copied->roots()[0], marker);
	EXPECT_EQ(copied->roots()[0]->val, marker->val);
	EXPECT_EQ(copied->roots()[0]->bonusOwner, marker->bonusOwner);
	EXPECT_NE(copied->roots()[2], owned);
	EXPECT_EQ(copied->roots()[2]->bonusOwner, PlayerColor(1));
	CMemorySerializer ordinary;
	EXPECT_EQ(ordinary.oser.version, Version::CURRENT);
	EXPECT_EQ(ordinary.iser.version, Version::CURRENT);
	EXPECT_NE(ordinary.oser.version, codec.version());
}

TEST(OwnedBonusCaptureCodecTest, Historical1157And1158ProfilesRemainSeparateFromCurrentPersistence)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto native = capabilities(Version::NEW_HORIZONS_COMMAND_AUTHORITY);
	ASSERT_NE(native, capabilities(Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS));
	const auto codec = OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_COMMAND_AUTHORITY, native);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN,
		capabilities(Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN)).version(), Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN);
	EXPECT_EQ(codec.version(), Version::NEW_HORIZONS_COMMAND_AUTHORITY);
	EXPECT_EQ(OwnedBonusCaptureCodec::current().version(), Version::NEW_HORIZONS_ITEM_EFFECTS);
	EXPECT_NE(OwnedBonusCaptureCodec::current().version(), codec.version());
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_COMMAND_AUTHORITY,
		capabilities(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES)), std::invalid_argument);
	auto partial = native;
	partial.passiveFactionSkills = false;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_COMMAND_AUTHORITY, partial),
		std::invalid_argument);
	auto marker = burn();
	ASSERT_TRUE(newHorizonsCreatureBurn::isBurn(marker.get()));
	auto owned = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::LUCK,
		BonusSource::OTHER, 2, BonusSourceID());
	owned->bonusOwner = PlayerColor(1);
	const auto copied = ownedBonusPayloads::copy({marker, marker, owned}, codec);
	ASSERT_EQ(copied->roots().size(), 3u);
	EXPECT_EQ(copied->roots()[0], copied->roots()[1]);
	EXPECT_NE(copied->roots()[0], marker);
	EXPECT_EQ(copied->roots()[0]->val, marker->val);
	EXPECT_EQ(copied->roots()[0]->bonusOwner, marker->bonusOwner);
	EXPECT_NE(copied->roots()[2], owned);
	EXPECT_EQ(copied->roots()[2]->bonusOwner, PlayerColor(1));
	auto invalidBurn = burn();
	invalidBurn->bonusOwner = PlayerColor(1);
	EXPECT_THROW(ownedBonusPayloads::copy({invalidBurn}, codec), std::runtime_error);
	CMemorySerializer persistence;
	EXPECT_EQ(persistence.oser.version, Version::CURRENT);
	EXPECT_EQ(persistence.iser.version, Version::CURRENT);
	EXPECT_NE(persistence.oser.version, codec.version());
}

TEST(OwnedBonusCaptureCodecTest, ActivatedOrdinaryCoefficientsAdmitAtEverySupportedEpochButNotBefore1153)
{
	for(const auto & row : activatedOrdinarySpecialties())
	{
		SCOPED_TRACE(row.hero);
		auto present = captured(false);
		for(const auto & [key, value] : row.coefficients)
			present["additionalSpecialties"]["ordinaryCreatureSpecialties"][key].Integer() = value;
		for(const auto [wire, profile] : {
			std::pair{Version::NEW_HORIZONS_CONSECRATED_ARMS, Version::NEW_HORIZONS_CONSECRATED_ARMS},
			{Version::NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS, Version::NEW_HORIZONS_CONSECRATED_ARMS},
			{Version::NEW_HORIZONS_REVISED_SPECIALTIES, Version::NEW_HORIZONS_CONSECRATED_ARMS},
			{Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES, Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES},
			{Version::NEW_HORIZONS_FORTRESS_SPECIALTIES, Version::NEW_HORIZONS_FORTRESS_SPECIALTIES},
			{Version::NEW_HORIZONS_CONFLUX_SPECIALTIES, Version::NEW_HORIZONS_CONFLUX_SPECIALTIES},
			{Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT, Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT}})
			EXPECT_EQ(OwnedBonusCaptureCodec::fromCapturedSpecialties(present, capabilities(wire)).version(), profile);
		EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(present,
			capabilities(Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES)), std::runtime_error);
	}
}

TEST(OwnedBonusCaptureCodecTest, ShippedAndPre0931SpecialtyTablesBothAdmitAtTheCurrentEpoch)
{
	const JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
	JsonNode shipped;
	shipped["additionalSpecialties"] = heroes["additionalSpecialties"];
	auto older = shipped;
	omitActivatedOrdinaryCoefficients(older);
	const auto & policy = shipped["additionalSpecialties"]["ordinaryCreatureSpecialties"];
	for(const auto & row : activatedOrdinarySpecialties())
		for(const auto & [key, value] : row.coefficients)
		{
			EXPECT_EQ(policy[key].Integer(), value) << key;
			EXPECT_FALSE(older["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().contains(key)) << key;
		}
	for(const auto & [hero, key] : deferredOrdinarySpecialties())
		EXPECT_FALSE(policy.Struct().contains(key)) << hero;
	for(const auto version : {Version::NEW_HORIZONS_CONSECRATED_ARMS, Version::CURRENT})
	{
		EXPECT_NO_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(shipped, capabilities(version)));
		EXPECT_NO_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(older, capabilities(version)));
	}
	auto malformed = shipped;
	malformed["additionalSpecialties"]["ordinaryCreatureSpecialties"].Struct().erase("stormWingsMinimumFlightDistance");
	EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(malformed, capabilities(Version::CURRENT)), std::runtime_error);
}



TEST(OwnedBonusCaptureCodecTest, ConfluxScalingMarkerRequiresItsOwnSemanticEpoch)
{
	const auto epoch = Version::NEW_HORIZONS_CONFLUX_SPECIALTIES;
	const auto current = capabilities(epoch);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(epoch, current).version(), epoch);
	JsonNode captured;
	captured["revisedSpecialties"]["version"].Integer() = 1;
	captured["revisedSpecialties"]["confluxLevelScaling"]["enabled"].Bool() = true;
	EXPECT_NO_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(captured, current));
	EXPECT_THROW(OwnedBonusCaptureCodec::fromCapturedSpecialties(captured,
		capabilities(Version::NEW_HORIZONS_FORTRESS_SPECIALTIES)), std::runtime_error);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(Version::NEW_HORIZONS_FORTRESS_SPECIALTIES,
		current), std::invalid_argument);
}


TEST(OwnedBonusCaptureCodecTest, EquipmentCodecOwnsSpellChronologyAndRejectsMismatchedCapabilities)
{
	const auto equipment = Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT;
	const auto conflux = Version::NEW_HORIZONS_CONFLUX_SPECIALTIES;
	const auto current = capabilities(equipment);
	ASSERT_TRUE(current.spellGroupChronology);
	ASSERT_FALSE(capabilities(conflux).spellGroupChronology);
	EXPECT_EQ(OwnedBonusCaptureCodec::fromSourceEpoch(equipment, current).version(), equipment);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(equipment, capabilities(conflux)), std::invalid_argument);
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceEpoch(conflux, current), std::invalid_argument);
	auto incomplete = current;
	incomplete.preciseDamagePremium = false;
	EXPECT_THROW(OwnedBonusCaptureCodec::fromSourceCapabilities(incomplete), std::invalid_argument);

	auto effect = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::LUCK,
		BonusSource::SPELL_EFFECT, -1, BonusSourceID());
	effect->spellApplicationOrder = 17;
	auto copied = ownedBonusPayloads::copy({effect, effect});
	ASSERT_EQ(copied->roots().size(), 2u);
	EXPECT_EQ(copied->roots()[0], copied->roots()[1]);
	EXPECT_NE(copied->roots()[0], effect);
	EXPECT_EQ(copied->roots()[0]->spellApplicationOrder, 17);
	effect->spellApplicationOrder = 20;
	EXPECT_EQ(copied->roots()[0]->spellApplicationOrder, 17);
}
}
