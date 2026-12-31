/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BattleSide.h"
#include "../bonuses/Bonus.h"
#include "../constants/EntityIdentifiers.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

class CGHeroInstance;
class CBattleInfoCallback;
class JsonNode;
struct BattleAttackInfo;
namespace battle { class Unit; }

/// Elemental Tides: captured Elemental Attunement policy 2. Every combat round
/// has one tide (Fire, Air, Water, Earth, repeating from round 1). The hero's
/// matching Elementals carry that round's tide bonuses as ordinary unit bonuses
/// that the server grants at round start and the bonus clock removes at round end.
namespace newHorizonsElementalTides
{
inline constexpr int POLICY_VERSION = 2;

enum class Tide : uint8_t { FIRE = 0, AIR = 1, WATER = 2, EARTH = 3 };
inline constexpr std::array<Tide, 4> CYCLE{Tide::FIRE, Tide::AIR, Tide::WATER, Tide::EARTH};

/// VCMI round 0 is the tactics/opening phase; the first fighting round is 1.
/// Tide = CYCLE[(round - 1) mod 4]; rounds before 1 have no tide.
constexpr std::optional<Tide> tideForRound(int32_t round)
{
	if(round < 1)
		return std::nullopt;
	return CYCLE[static_cast<size_t>((round - 1) % 4)];
}
constexpr Tide nextTide(Tide tide)
{
	return CYCLE[(static_cast<size_t>(tide) + 1) % 4];
}
/// The family mask shared with Attunement: Air=1, Fire=2, Water=4, Earth=8.
constexpr uint8_t familyMask(Tide tide)
{
	switch(tide)
	{
		case Tide::FIRE: return 2;
		case Tide::AIR: return 1;
		case Tide::WATER: return 4;
		case Tide::EARTH: return 8;
	}
	return 0;
}
DLL_LINKAGE std::string_view tideKey(Tide tide);

enum class Perk : uint8_t
{
	EMBER_WAKE, GALE_STRIKE, RIPTIDE, BEDROCK, // Basic
	SPIRIT_CURRENT, CONFLUENCE, EBB, SWELL, // Advanced
	PHOENIX_TIDE, LINGERING_TIDE // Expert
};
inline constexpr size_t PERK_COUNT = 10;
/// Stable perk identity suffix under new-horizons:elementalRebirth.
DLL_LINKAGE std::string_view perkSuffix(Perk perk);

/// Live hero inputs; Skill ranks and perks do not change during a combat.
struct DLL_LINKAGE Profile
{
	int rank = 0;
	std::array<bool, PERK_COUNT> perks{};
	/// The hero has the Homeland Regalia.
	bool regalia = false;
	bool has(Perk perk) const { return rank > 0 && perks[static_cast<size_t>(perk)]; }
	bool operator==(const Profile &) const = default;
};

/// Per-rank coefficients (index 0 unused). Policy 2 freezes them.
struct Coefficients
{
	static constexpr std::array<int, 4> fireDamagePercent{0, 25, 35, 50};
	static constexpr std::array<int, 4> airInitiativePercent{0, 25, 35, 50};
	static constexpr std::array<int, 4> airAttack{0, 3, 5, 7};
	static constexpr std::array<int, 4> airSpeed{0, 1, 2, 3};
	static constexpr std::array<int, 4> waterDefense{0, 3, 5, 7};
	static constexpr std::array<int, 4> waterSlowPercent{0, 15, 20, 25};
	static constexpr std::array<int, 4> earthPhysicalReductionBasisPoints{0, 1500, 2500, 3500};
	static constexpr int earthRetaliations = 1;
	static constexpr int emberWakeDefensePercent = 20;
	static constexpr int bedrockPhysicalReductionPercent = 10;
	static constexpr int confluencePercentPerTide = 3;
	static constexpr int confluenceMaximumPercent = 12;
	static constexpr int ebbReductionPercent = 10;
	static constexpr int swellMaximumHealthPercent = 10;
};

DLL_LINKAGE bool usesTides(const JsonNode & capturedPerkRules);
DLL_LINKAGE bool usesTides(const CGHeroInstance * hero);
DLL_LINKAGE Profile captureProfile(const CGHeroInstance * hero);
/// The profile of the hero whose army the unit originally fought for.
DLL_LINKAGE Profile unitProfile(const CBattleInfoCallback & battle, const battle::Unit & unit);
/// True when either fighting hero shows the tide indicator.
DLL_LINKAGE bool battleHasTides(const CBattleInfoCallback & battle);

enum class Rider : uint8_t { NONE, ELEMENTAL, BIRD, SPIRIT };
DLL_LINKAGE Rider riderKind(CreatureID creature);
/// Elemental family of the creature (0 for non-Elementals).
DLL_LINKAGE uint8_t elementalFamily(CreatureID creature);

/// Strength (100 full, 50 half) with which the creature rides the tide, 0 if not.
DLL_LINKAGE int baseStrength(const Profile & profile, CreatureID creature, Tide tide);

/// Every bonus the unit should carry for the round. Empty without a profile or tide.
DLL_LINKAGE std::vector<Bonus> roundBonuses(const Profile & profile, CreatureID creature, int32_t round);
DLL_LINKAGE bool isTideBonus(const Bonus * bonus);
/// Strength with which the unit currently carries the tide, from its marker bonus.
DLL_LINKAGE int ridingStrength(const battle::Unit & unit, Tide tide);
/// The tide the unit carries this round at the highest strength, if any.
DLL_LINKAGE std::optional<Tide> ridingTide(const battle::Unit & unit, int32_t round);

/// Water-tide slow and Riptide: Speed and Initiative down until the next activation.
DLL_LINKAGE std::vector<Bonus> slowBonuses(int percent);
DLL_LINKAGE std::vector<Bonus> emberWakeBonuses(int percent);
DLL_LINKAGE bool isTideDebuff(const Bonus * bonus);

/// On-hit effects of an attack by `attacker` on `target` in `round`.
struct HitEffects
{
	int slowPercent = 0;
	int emberWakePercent = 0;
	bool any() const { return slowPercent > 0 || emberWakePercent > 0; }
};
DLL_LINKAGE HitEffects attackerHitEffects(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit & target);
/// Riptide: slow applied to an enemy that melee-attacks a Water-tide stack.
DLL_LINKAGE int riptidePercent(const CBattleInfoCallback & battle, const battle::Unit & defender,
	const battle::Unit & attacker);
/// Bedrock: physical damage reduction for a stack adjacent to a friendly Earth-tide stack.
DLL_LINKAGE int bedrockReductionPercent(const CBattleInfoCallback & battle, const BattleAttackInfo & info);
/// Swell temporary HP granted to a full-strength rider when its tide begins.
DLL_LINKAGE int64_t swellHitPoints(const Profile & profile, const battle::Unit & unit, int32_t round);
/// Marker bonus carrying the granted Swell amount for round-end expiry.
DLL_LINKAGE Bonus swellMarker(int64_t amount);
DLL_LINKAGE int64_t swellGranted(const battle::Unit & unit);
}
