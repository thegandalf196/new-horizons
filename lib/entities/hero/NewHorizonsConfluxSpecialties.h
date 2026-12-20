/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsCastleAdventureSpecialties.h"
#include <optional>
#include <string_view>
class CGHeroInstance;
class JsonNode;
namespace newHorizonsHeroes
{
struct StormHeraldRules
{
	/// Historical captures only: Air Elementals became shooters through the specialty.
	int shots = 0;
	int jumps = 0;
	int levelsPerAdditionalJump = 0;
	int maximumJumps = 0;
	bool operator==(const StormHeraldRules &) const = default;
};
struct AvleesGiftRules
{
	int baseProtectionPercent = 0;
	int protectionPercentPerLevel = 0;
	int maximumProtectionPercent = 0;
	int retaliations = 0;
	int levelsPerAdditionalRetaliation = 0;
	int maximumRetaliations = 0;
	int speed = 0;
	int damagePercent = 0;
	int percentOfBasePerLevel = 0;
	bool operator==(const AvleesGiftRules &) const = default;
};
struct ChildOfFlameRules
{
	int firebirdRebirthPercent = 0;
	int phoenixBonusPercentPerLevel = 0;
	int maximumPhoenixBonusPercent = 0;
	bool operator==(const ChildOfFlameRules &) const = default;
};
struct StonecallerGrowthRules
{
	int damagePercentPerLevel = 0;
	int maximumDamagePercent = 0;
	bool operator==(const StonecallerGrowthRules &) const = default;
};
struct UndertowGrowthRules
{
	int defensePerHit = 0;
	int increasedDefensePerHit = 0;
	int increasedLevel = 0;
	bool operator==(const UndertowGrowthRules &) const = default;
};
struct EarthshaperRules
{
	int healthPercent = 0;
	int defense = 0;
	int percentOfBasePerLevel = 0;
	bool operator==(const EarthshaperRules &) const = default;
};
struct LivingInfernoGrowthRules
{
	int percentOfBasePerLevel = 0;
	bool operator==(const LivingInfernoGrowthRules &) const = default;
};
struct RisingTideGrowthRules
{
	int creaturesPerRound = 0;
	int levelsPerAdditionalCreature = 0;
	bool operator==(const RisingTideGrowthRules &) const = default;
};
struct WallOfFlameRules
{
	int damagePercentPerLevel = 0;
	int maximumDamagePercent = 0;
	int extraRounds = 0;
	bool operator==(const WallOfFlameRules &) const = default;
};
struct EarthsingerRules
{
	int potencyPercentPerLevel = 0;
	int maximumPotencyPercent = 0;
	int quicksandHoldRounds = 0;
	int levelsPerAdditionalHoldRound = 0;
	int maximumQuicksandHoldRounds = 0;
	bool operator==(const EarthsingerRules &) const = default;
};
struct BattleTestedRules
{
	int spellPowerPerVictory = 0;
	int maximumSpellPowerPerLevel = 0;
	bool operator==(const BattleTestedRules &) const = default;
};
/// Gelare's Wise Benefactor. RETIRED (2026-12-08) for Elandris's Connoisseur of Ancient
/// Tomes: never shipped in a new capture; kept so a capture that holds the row still plays.
struct WiseBenefactorRules
{
	int goldPerSpellLevel = 0;
	int goldBonusPercentPerLevel = 0;
	bool operator==(const WiseBenefactorRules &) const = default;
};
/// Elandris (core:gelare): House of Wisdom scroll discount in percent,
/// min(maximumPercent, basePercent + percentPerLevel x hero level).
struct DLL_LINKAGE AncientTomesRules
{
	int basePercent = 0;
	int percentPerLevel = 0;
	int maximumPercent = 0;
	int at(int level) const;
	bool operator==(const AncientTomesRules &) const = default;
};
struct DLL_LINKAGE ConfluxSpecialtyRules
{
	bool levelScaling = false;
	std::optional<StormHeraldRules> stormHerald;
	std::optional<AvleesGiftRules> avleesGift;
	std::optional<ChildOfFlameRules> childOfFlame;
	std::optional<StonecallerGrowthRules> stonecallerGrowth;
	std::optional<UndertowGrowthRules> undertowGrowth;
	std::optional<EarthshaperRules> earthshaper;
	std::optional<LivingInfernoGrowthRules> livingInfernoGrowth;
	std::optional<RisingTideGrowthRules> risingTideGrowth;
	std::optional<WallOfFlameRules> wallOfFlame;
	std::optional<EarthsingerRules> earthsinger;
	std::optional<BattleTestedRules> battleTested;
	std::optional<WiseBenefactorRules> wiseBenefactor; // retired, never shipped in new captures
	std::optional<AncientTomesRules> ancientTomes;
	std::optional<LevelScaledValue> goldNose;
	bool operator==(const ConfluxSpecialtyRules &) const = default;
};
DLL_LINKAGE void validateConfluxSpecialtyRows(const JsonNode &);
DLL_LINKAGE ConfluxSpecialtyRules confluxSpecialtyRules(const JsonNode &);
DLL_LINKAGE const ConfluxSpecialtyRules * confluxRules(const CGHeroInstance *, const char * heroKey);
DLL_LINKAGE bool confluxSpecialtyRetiresHistorical(const CGHeroInstance &);
DLL_LINKAGE bool isConfluxScalingCoefficient(std::string_view);
DLL_LINKAGE bool requiresConfluxSpecialtyFormat(const JsonNode &);
}
