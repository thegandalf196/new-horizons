/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsCastleAdventureSpecialties.h"
#include <optional>
#include "../../constants/EntityIdentifiers.h"
class JsonNode;
class CGHeroInstance;
class CSpell;
namespace newHorizonsHeroes
{
struct GoldSnifferRules
{
	int goldBonusPercent = 0;
	int goldBonusBasisPointsPerLevel = 0;
	int maximumGoldBonusPercent = 0;
	int otherResources = 0;
	int levelsPerAdditionalResource = 0;
	bool operator==(const GoldSnifferRules &) const = default;
};
struct RunningStartRules
{
	int movementStepPercent = 0;
	int speedPerStep = 0;
	int initiativePerStepPercent = 0;
	int initiativePerStepBasisPointsPerLevel = 0;
	int maximumInitiativePerStepPercent = 0;
	bool operator==(const RunningStartRules &) const = default;
};
struct SiegeSapperRules
{
	LevelScaledValue defenseIgnorePercent;
	int maximumCombinedDefenseIgnorePercent = 0;
	LevelScaledValue structuralDamagePercent;
	bool operator==(const SiegeSapperRules &) const = default;
};
struct PlaguebearerRules
{
	int damagePercentPerLevel = 0;
	int maximumDamagePercent = 0;
	bool operator==(const PlaguebearerRules &) const = default;
};
struct SoulBinderRules
{
	int levelsPerVictim = 0;
	int echoPercentPerLevel = 0;
	int maximumEchoPercent = 0;
	bool operator==(const SoulBinderRules &) const = default;
};
struct StonefallRules
{
	int damagePercentPerLevel = 0;
	int maximumDamagePercent = 0;
	int meteorShowerLevel = 0;
	bool operator==(const StonefallRules &) const = default;
};
struct CrystallizedManaRules
{
	int manaPerCrystalPermille = 0;
	int manaReductionPermillePerLevel = 0;
	int minimumManaPerCrystalPermille = 0;
	int maximumCrystal = 0;
	bool operator==(const CrystallizedManaRules &) const = default;
};
struct FeatheredFeintRules
{
	int attacks = 0;
	int levelsPerAdditionalAttack = 0;
	int maximumAttacks = 0;
	bool operator==(const FeatheredFeintRules &) const = default;
};
struct MutatedBroodRules
{
	int attackDefense = 0;
	int levelsPerAdditionalPoint = 0;
	int maximumAttackDefense = 0;
	int reach = 0;
	bool operator==(const MutatedBroodRules &) const = default;
};
struct ToxicStingRules
{
	int baseChancePercent = 0;
	int chancePercentPerLevel = 0;
	int maximumChancePercent = 0;
	bool operator==(const ToxicStingRules &) const = default;
};
struct DLL_LINKAGE DungeonSpecialtyRules
{
	std::optional<FeatheredFeintRules> featheredFeint;
	std::optional<MutatedBroodRules> mutatedBrood;
	std::optional<ToxicStingRules> toxicSting;
	std::optional<GoldSnifferRules> goldSniffer;
	std::optional<RunningStartRules> runningStart;
	std::optional<SiegeSapperRules> siegeSapper;
	std::optional<PlaguebearerRules> plaguebearer;
	std::optional<SoulBinderRules> soulBinder;
	std::optional<LevelScaledValue> mindtapManaPermille;
	std::optional<StonefallRules> stonefall;
	std::optional<CrystallizedManaRules> crystallizedMana;
	std::optional<LevelScaledValue> ironAndShadow;
	bool operator==(const DungeonSpecialtyRules &) const = default;
};
DLL_LINKAGE bool requiresDungeonSpecialtyFormat(const JsonNode &);
DLL_LINKAGE void validateDungeonSpecialtyRows(const JsonNode &);
DLL_LINKAGE DungeonSpecialtyRules dungeonSpecialtyRules(const JsonNode &);
DLL_LINKAGE const DungeonSpecialtyRules * dungeonRules(const CGHeroInstance *, const char * heroKey);
DLL_LINKAGE int plaguebearerDamagePercent(const CGHeroInstance *);
DLL_LINKAGE int soulBinderAdditionalVictims(const CGHeroInstance *);
DLL_LINKAGE int soulBinderEchoPercent(const CGHeroInstance *);
DLL_LINKAGE int mindtapManaPermille(const CGHeroInstance *);
DLL_LINKAGE int stonefallDamagePercent(const CGHeroInstance *);
DLL_LINKAGE bool isStonefallSpell(SpellID);
DLL_LINKAGE void learnStonefallSpells(CGHeroInstance &);
DLL_LINKAGE bool stonefallAllowsSpell(const CGHeroInstance &, SpellID);
DLL_LINKAGE int crystallizedManaCrystal(const CGHeroInstance *, int64_t netManaSpent);
DLL_LINKAGE int ironAndShadowDamagePercent(const CGHeroInstance *);
DLL_LINKAGE bool dungeonSpecialtyRetiresHistorical(const CGHeroInstance &);
}
