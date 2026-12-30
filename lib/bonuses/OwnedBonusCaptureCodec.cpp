/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "OwnedBonusCaptureCodec.h"
#include "../entities/hero/NewHorizonsSpecialtySerialization.h"
#include <stdexcept>
namespace
{
struct CodecFeatures
{
	using Version = ESerializationVersion;
	Version version;
	bool hasFeature(Version feature) const { return version >= feature; }
};
}
OwnedBonusCaptureCodec OwnedBonusCaptureCodec::current()
{
	using Context = newHorizonsHeroes::SpecialtySerializationContext;
	return fromSourceEpoch(ESerializationVersion::CURRENT, Context::fromHandler(CodecFeatures{ESerializationVersion::CURRENT}));
}
OwnedBonusCaptureCodec OwnedBonusCaptureCodec::fromSourceEpoch(ESerializationVersion epoch,
	const newHorizonsHeroes::SpecialtySerializationContext & capabilities)
{
	using Version = ESerializationVersion;
	Version profile;
	switch(epoch)
	{
	case Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES:
	case Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION:
		profile = Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES;
		break;
	case Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES:
	case Version::NEW_HORIZONS_OPTIONAL_QUICK_STUDY:
		profile = Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES;
		break;
	case Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS:
	case Version::NEW_HORIZONS_FACTION_SKILL_REVISIONS: // No new Bonus-only representation.
		profile = Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS;
		break;
	case Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN:
		profile = Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN;
		break;
	case Version::NEW_HORIZONS_COMMAND_AUTHORITY:
		profile = Version::NEW_HORIZONS_COMMAND_AUTHORITY;
		break;
	case Version::NEW_HORIZONS_FOUR_OFFER_PROGRESSION: // No new Bonus-only representation.
	case Version::NEW_HORIZONS_ESTATES:
	case Version::NEW_HORIZONS_SORCERY_RETIREMENT: // Removed mechanics add no Bonus representation.
	case Version::NEW_HORIZONS_SHARED_CAPTURED_RULES: // Rule ownership adds no Bonus representation.
	case Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY:
		profile = Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY;
		break;
	case Version::NEW_HORIZONS_CONSECRATED_ARMS:
	case Version::NEW_HORIZONS_DOUBLE_CAST_CHOSEN_PRAYERS: // Battle state and action fields only.
	case Version::NEW_HORIZONS_REVISED_SPECIALTIES: // Captured rule documents only.
	case Version::NEW_HORIZONS_SYLVAN_AMBUSH: // Plain unit state and captured rules only.
	case Version::NEW_HORIZONS_WARCAST: // Order snapshot fields and captured rules only.
	case Version::NEW_HORIZONS_NECROPOLIS_SPECIALTIES:
	case Version::NEW_HORIZONS_DUNGEON_SPECIALTIES:
	case Version::NEW_HORIZONS_MARCH_LEFT: // Plain stack state and a packet flag only.
		profile = Version::NEW_HORIZONS_CONSECRATED_ARMS;
		break;
	case Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES:
		profile = Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES;
		break;
	case Version::NEW_HORIZONS_ACTIVATION_INPUT_READY: // Packet and battle scalar only.
	case Version::NEW_HORIZONS_CONFLUX_SPECIALTIES: // Stronger Prismatic Vanguard values, same wire fields.
		profile = Version::NEW_HORIZONS_CONFLUX_SPECIALTIES;
		break;
	case Version::NEW_HORIZONS_FORTRESS_SPECIALTIES:
		// Fortress admits stronger existing Poison and Cripple values which the
		// previous semantic codec deliberately rejects, without new wire fields.
		profile = Version::NEW_HORIZONS_FORTRESS_SPECIALTIES;
		break;
	case Version::NEW_HORIZONS_CARAVANS: // Detached cargo retains the current Bonus representation.
	case Version::NEW_HORIZONS_GOVERNOR_RESEARCH: // Town research state only.
	case Version::NEW_HORIZONS_GOVERNORS: // Administration and jurisdiction state only.
	case Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS: // Regional project state only.
	case Version::NEW_HORIZONS_FIRST_TAVERN_HIRE: // Player recruitment state only.
	case Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS: // Intrinsic town ID and settings only.
	case Version::NEW_HORIZONS_GOVERNOR_TERRAIN_PROTOTYPES: // Governor project rules and receipts only.
	case Version::NEW_HORIZONS_BATTLE_STALEMATE: // Battle round-limit window only.
	case Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT:
	case Version::NEW_HORIZONS_CART_STORES: // Artifact-instance scalar and packet only.
	case Version::NEW_HORIZONS_QUARTERMASTER: // Captured roster and Cart receipts only.
	case Version::NEW_HORIZONS_LEADERSHIP_BYPASS: // Saved match-wide cheat flag only.
	case Version::NEW_HORIZONS_LEADERSHIP_MODES: // Match Leadership mode and its request only.
	case Version::NEW_HORIZONS_GOVERNORS_OPTION: // New-game Governors request only.
	case Version::NEW_HORIZONS_DAYS_MARCH_OPTION: // Match Day's March switch and its request only.
	case Version::NEW_HORIZONS_CARAVANS_OPTION: // New-game Caravans request only.
	case Version::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION: // Governor project rules and receipts only.
	case Version::NEW_HORIZONS_SECRET_TUNNEL: // Town building bonuses rebuilt on load only.
	case Version::NEW_HORIZONS_ELEMENTAL_NEXUS: // Town Elemental Nexus mode only.
	case Version::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS: // Captured Quartermaster roster refresh only.
	case Version::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS: // Captured rule documents only.
	case Version::NEW_HORIZONS_STANDING_CART_EFFECTS: // Battle side and unit-state Cart fields only.
	case Version::NEW_HORIZONS_HOUSE_OF_WISDOM_REFRESH: // Town House of Wisdom refresh month only.
	case Version::NEW_HORIZONS_GOVERNOR_FACTION_PROGRAMS: // Governor faction programs and receipts only.
	case Version::NEW_HORIZONS_TENT_ACTIONS: // Unit Tent tonic state only.
	case Version::NEW_HORIZONS_ELEMENTAL_TIDES: // Captured rules only; tide bonuses use existing types.
	case Version::NEW_HORIZONS_ON_HIT_CART_EFFECTS: // Unit Hellforge ignition state only.
	case Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS: // Town specialization rules and weekly visit week only.
	case Version::NEW_HORIZONS_REINFORCED_MACHINES: // Captured rules and plain Sylvan Tactics side state only.
		profile = Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT;
		break;
	case Version::NEW_HORIZONS_RESISTANCE: // The two Resistance bonus types, refused by older writers.
		profile = Version::NEW_HORIZONS_RESISTANCE;
		break;
	case Version::NEW_HORIZONS_RESISTANCE_RULES: // Minimum format raised only; no new wire field.
	case Version::NEW_HORIZONS_UNIFIED_ACTIVATION: // CStack unified activation fields only; bonus profile unchanged.
	case Version::NEW_HORIZONS_OPPORTUNITY_ATTACK: // CStack opportunityAttacksUsed only; bonus profile unchanged.
	case Version::NEW_HORIZONS_CLEAVE_STATE: // Unit Cleave use only; the Magic Shot and Grounding bonus profile.
	case Version::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING: // The Magic Shot and Spell Grounding bonus types, refused by older writers.
		profile = Version::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING;
		break;
	case Version::NEW_HORIZONS_MAP_RICHNESS: // Random map options only.
	case Version::NEW_HORIZONS_CHAMPION_CLASSES: // The hero's champion class and one bonus source; no bonus layout change.
	case Version::NEW_HORIZONS_STANCES: // Stances of battles and heroes only.
	case Version::NEW_HORIZONS_SMALL_ATTRIBUTES: // The hero seed of the match, hero rules and one removed hero counter; no bonus layout change.
	case Version::NEW_HORIZONS_TOURNAMENT_RETURN: // A tournament option only.
	case Version::NEW_HORIZONS_DIFFICULTY_CHOICES: // Starting resources of StartInfo only.
	case Version::NEW_HORIZONS_MERCHANT_RESERVATIONS: // A slot of the town merchants only.
	case Version::NEW_HORIZONS_SEALED_LANDS: // A random map option only.
	case Version::NEW_HORIZONS_TOURNAMENT: // Tournament schedule and score only.
	case Version::NEW_HORIZONS_HERO_SIGHTINGS: // Where rival heroes were last seen only.
	case Version::NEW_HORIZONS_WEEKLY_STRUCTURES: // Flags and payments of map objects only; the bonus profile of the 0.97 artifacts.
	case Version::NEW_HORIZONS_REMEMBERED_OBJECTS: // Fog of War switch and memory only; the item effects bonus profile.
	case Version::NEW_HORIZONS_ITEM_EFFECTS: // The bonus types of the 0.97 artifacts, refused by older writers.
		profile = Version::NEW_HORIZONS_ITEM_EFFECTS;
		break;
	case Version::NEW_HORIZONS_OUTFITS: // Hero equipment state only; the Hazardous Beasts bonus profile.
	case Version::NEW_HORIZONS_ITEM_MOVEMENT: // Hero item Movement of the day only; the Hazardous Beasts bonus profile.
	case Version::NEW_HORIZONS_PENDING_HERO_CHOICES: // Hero choice queue only; the Hazardous Beasts bonus profile.
	case Version::NEW_HORIZONS_INSPECTED_NEUTRAL_ARMIES: // Neutral army state only; the Hazardous Beasts bonus profile.
	case Version::NEW_HORIZONS_HAZARDOUS_BEASTS: // The two Hazardous Beasts bonus types, refused by older writers.
		profile = Version::NEW_HORIZONS_HAZARDOUS_BEASTS;
		break;
	default:
		throw std::invalid_argument("Unknown owned bonus source epoch");
	}
	const auto codec = fromSourceCapabilities(capabilities);
	if(codec.version() != profile)
		throw std::invalid_argument("Source epoch and owned bonus capability profile disagree");
	return codec;
}
OwnedBonusCaptureCodec OwnedBonusCaptureCodec::fromSourceCapabilities(
	const newHorizonsHeroes::SpecialtySerializationContext & capabilities)
{
	using Version = ESerializationVersion;
	using Context = newHorizonsHeroes::SpecialtySerializationContext;
	const auto bonusProfile = [](Context profile)
	{
		profile.necropolisSpecialties = false;
		profile.dungeonSpecialties = false;
		return profile;
	};
	const auto sourceProfile = bonusProfile(capabilities);
	const auto matches = [&](Version epoch)
	{
		return sourceProfile == bonusProfile(Context::fromHandler(CodecFeatures{epoch}));
	};
	Version version;
	// Explicit known epochs, independent of which writer epoch CURRENT selects.
	if(matches(Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES))
		version = Version::NEW_HORIZONS_ORDINARY_COMBAT_SPECIALTIES;
	else if(matches(Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES))
		version = Version::NEW_HORIZONS_EXTENDED_ORDINARY_SPECIALTIES;
	else if(matches(Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS))
		version = Version::NEW_HORIZONS_PASSIVE_FACTION_SKILLS;
	else if(matches(Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN))
		version = Version::NEW_HORIZONS_NATIVE_RULES_REDESIGN;
	else if(matches(Version::NEW_HORIZONS_COMMAND_AUTHORITY))
		version = Version::NEW_HORIZONS_COMMAND_AUTHORITY;
	else if(matches(Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY))
		version = Version::NEW_HORIZONS_LEADERSHIP_EFFICIENCY;
	else if(matches(Version::NEW_HORIZONS_CONSECRATED_ARMS))
		version = Version::NEW_HORIZONS_CONSECRATED_ARMS;
	else if(matches(Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES))
		version = Version::NEW_HORIZONS_STRONGHOLD_SPECIALTIES;
	else if(matches(Version::NEW_HORIZONS_FORTRESS_SPECIALTIES))
		version = Version::NEW_HORIZONS_FORTRESS_SPECIALTIES;
	else if(matches(Version::NEW_HORIZONS_CONFLUX_SPECIALTIES))
		version = Version::NEW_HORIZONS_CONFLUX_SPECIALTIES;
	else if(matches(Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT))
		version = Version::NEW_HORIZONS_FACTION_SUPPORT_EQUIPMENT;
	else if(matches(Version::NEW_HORIZONS_RESISTANCE))
		version = Version::NEW_HORIZONS_RESISTANCE;
	else if(matches(Version::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING))
		version = Version::NEW_HORIZONS_MAGIC_SHOT_AND_GROUNDING;
	else if(matches(Version::NEW_HORIZONS_HAZARDOUS_BEASTS))
		version = Version::NEW_HORIZONS_HAZARDOUS_BEASTS;
	else if(matches(Version::NEW_HORIZONS_ITEM_EFFECTS))
		version = Version::NEW_HORIZONS_ITEM_EFFECTS;
	else throw std::invalid_argument("Unknown or partial owned bonus capture capabilities");
	return OwnedBonusCaptureCodec(version);
}
OwnedBonusCaptureCodec OwnedBonusCaptureCodec::fromCapturedSpecialties(const JsonNode & captured,
	const newHorizonsHeroes::SpecialtySerializationContext & capabilities)
{
	const auto codec = fromSourceCapabilities(capabilities);
	newHorizonsHeroes::validateCapturedSpecialtiesSerialization(captured, capabilities);
	return codec;
}
