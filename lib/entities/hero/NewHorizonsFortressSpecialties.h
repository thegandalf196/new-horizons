/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsCastleAdventureSpecialties.h"
#include <optional>
#include <memory>
#include <vector>
class JsonNode;
struct Bonus;
struct BonusSerializationContext;
class CGHeroInstance;
namespace battle { class Unit; }
namespace newHorizonsHeroes
{
struct WindWitchRules
{
	int speed = 0;
	int increasedSpeed = 0;
	int increasedFromLevel = 0;
	int seaMovementPercent = 0;
	bool operator==(const WindWitchRules &) const = default;
};
struct DiligentStudentRules
{
	int knowledgePerLevel = 0;
	int increasedKnowledgePerLevel = 0;
	int increasedFromLevel = 0;
	bool operator==(const DiligentStudentRules &) const = default;
};
struct DLL_LINKAGE FortressSpecialtyRules
{
	bool levelScaling = false;
	std::optional<int> marshSharpshooter;
	std::optional<int> holdout;
	std::optional<LevelScaledValue> stoneGaze;
	std::optional<LevelScaledValue> witheringHex;
	std::optional<LevelScaledValue> hydraKeeper;
	std::optional<WindWitchRules> windWitch;
	std::optional<LevelScaledValue> mending;
	std::optional<DiligentStudentRules> diligentStudent;
	bool operator==(const FortressSpecialtyRules &) const = default;
};
DLL_LINKAGE std::vector<std::shared_ptr<Bonus>> stoneGazeBaseCreatureBonuses(const CGHeroInstance &);
DLL_LINKAGE void validateFortressSpecialtyRows(const JsonNode &);
DLL_LINKAGE FortressSpecialtyRules fortressSpecialtyRules(const JsonNode &);
DLL_LINKAGE const FortressSpecialtyRules * fortressRules(const CGHeroInstance *, const char *);
DLL_LINKAGE bool fortressSpecialtyRetiresHistorical(const CGHeroInstance &);
/// Merist's Hydra Keeper: her Hydras have Immortal Flesh from Advanced Handling of Hazardous
/// Beasts, one rank early. One hero bonus whose limiters read the Hydra line and the Skill's
/// rank marker, so it follows the rank without being refreshed. Idempotent.
constexpr int HYDRA_KEEPER_IMMORTAL_FLESH_RANK = 2;
DLL_LINKAGE void installFortressSpecialtyBonuses(CGHeroInstance & hero);
/// Tazar's Holdout: Melee and Ranged Resistance of his Holding stacks, 5% plus 1% per 4 hero
/// levels, at most 10%; 0 for any other hero.
constexpr int HOLDOUT_MAX_BASIS_POINTS = 1000;
DLL_LINKAGE int holdoutResistanceBasisPoints(const CGHeroInstance *);
DLL_LINKAGE void validateFortressBonusSerialization(const Bonus &, BonusSerializationContext);
DLL_LINKAGE bool fortressLevelScaling(const CGHeroInstance *);
DLL_LINKAGE int stoneGazeBonusBasisPoints(const CGHeroInstance *);
DLL_LINKAGE int deathStareChanceBasisPoints(const battle::Unit &, const CGHeroInstance *, int basePercent);
DLL_LINKAGE int marshSharpshooterDamageBasisPoints(const CGHeroInstance *);
DLL_LINKAGE int marshSharpshooterDamagePercent(const CGHeroInstance *);
}
