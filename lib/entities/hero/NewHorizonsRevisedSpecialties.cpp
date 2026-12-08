/*
 * Part of VCMI / New Horizons.
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "NewHorizonsSpecialtyArtwork.h"
#include "NewHorizonsRevisedSpecialties.h"
#include "NewHorizonsNecropolisRetainedSpecialties.h"
#include "NewHorizonsNecropolisCombatSpecialties.h"
#include "NewHorizonsConfluxSpecialties.h"
#include "../../battle/NewHorizonsConfluxCombatSpecialties.h"
#include "NewHorizonsCastleAdventureSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsRuleValidation.h"
#include "CHero.h"
#include "../../bonuses/Bonus.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../mapObjects/CGTownInstance.h"
#include "../../nativeRules/CompiledDevelopmentRules.h"
#include "NewHorizonsOrdinaryCreatureSpecialties.h"
#include "NewHorizonsPassiveSpecialtyBonuses.h"
#include "NewHorizonsCastleSpecialties.h"
#include "NewHorizonsRampartSpecialties.h"
#include "NewHorizonsAcademySpecialties.h"
#include "NewHorizonsInfernoSpecialties.h"
#include "NewHorizonsHoardedPower.h"
#include "NewHorizonsDungeonSpecialties.h"
#include "NewHorizonsDefaultHeroRoster.h"
#include "NewHorizonsStrongholdSpecialties.h"
#include "NewHorizonsFortressSpecialties.h"
#include "../../bonuses/BonusSelector.h"

#include <array>
#include <limits>

namespace newHorizonsHeroes
{
namespace
{
constexpr auto REVISED_ROW = "revisedSpecialties";
constexpr auto CLAVIUS = "core:clavius";

const JsonNode * revisedRow(const JsonNode & development, const char * child)
{
	if(!development.isStruct() || !development.Struct().contains(REVISED_ROW) || !usesRules(development))
		return nullptr;
	const auto & row = development[REVISED_ROW];
	return row.isStruct() && row.Struct().contains(child) ? &row[child] : nullptr;
}

bool isHero(const CGHeroInstance & hero, const char * key)
{
	return hero.getHeroType() && hero.getHeroType()->getJsonKey() == key;
}

enum class Growth
{
	PercentOfBase, // authored value x (1 + rate x (level - 1)), the +3%/level rule
	PerLevel, // authored value + fixed amount x (level - 1)
	PerTenLevels // authored value + fixed amount x floor(level / 10)
};

struct ScaledCoefficient
{
	std::string_view key;
	Growth growth;
	int amountPerLevel; // used by PerLevel only
	int maximum; // hard cap; physical reduction 75%, chances 100%
};

constexpr int UNCAPPED = 1000000;
// Coefficients the 2026-11-20 faction tables put on the level rule.
constexpr std::array<ScaledCoefficient, 31> scaledCoefficients{{
	{"relentlessBarrageDamagePercent", Growth::PercentOfBase, 0, UNCAPPED}, // Valeska
	{"shieldAndSwordPhysicalReductionPercent", Growth::PercentOfBase, 0, 75}, // Sorsha
	{"pointBlankShotDamageBonusPercent", Growth::PercentOfBase, 0, UNCAPPED}, // Christian
	{"lanceFormationDefensePerHex", Growth::PercentOfBase, 0, 100}, // Tyris
	{"lanceFormationMaximumDefense", Growth::PercentOfBase, 0, 100}, // Tyris
	{"consecratedTargetDefenseIgnorePercent", Growth::PercentOfBase, 0, 100}, // Ingham
	{"stoneSentinelReductionPercent", Growth::PercentOfBase, 0, 75}, // Piquedram
	{"dispellingShotMageChancePercent", Growth::PercentOfBase, 0, 100}, // Theodorus
	{"dispellingShotArchMageChancePercent", Growth::PercentOfBase, 0, 100}, // Theodorus
	{"cinderReprisalDamagePercent", Growth::PercentOfBase, 0, UNCAPPED}, // Rashka
	{"demonicSolidarityReductionPercent", Growth::PercentOfBase, 0, 75}, // Marius
	{"scorchingImpactDamageReductionPercent", Growth::PercentOfBase, 0, 75}, // Calh
	{"cruelOverseerDefenseReduction", Growth::PercentOfBase, 0, UNCAPPED}, // Nymus
	{"graveDustHealingReductionBasisPoints", Growth::PercentOfBase, 0, 10000}, // Moandor
	{"undyingHealingHP", Growth::PerLevel, 5, UNCAPPED}, // Straker: 100 HP, +5 HP per level
	{"resistanceAuraPoints", Growth::PercentOfBase, 0, 75}, // Clancy
	{"runicReflectionChancePercent", Growth::PercentOfBase, 0, 100}, // Ufretin: Dwarf 20%, Battle Dwarf 40%
	{"heavyBatterySiegeTermBonusPercent", Growth::PercentOfBase, 0, UNCAPPED},
	{"goblinFrenzyDamagePercent", Growth::PercentOfBase, 0, UNCAPPED},
	{"ridersExploitDamagePercent", Growth::PercentOfBase, 0, UNCAPPED},
	{"furyOfTheHordeAttack", Growth::PercentOfBase, 0, UNCAPPED},
	{"furyOfTheHordeDefense", Growth::PercentOfBase, 0, UNCAPPED},
	{"furyOfTheHordeDamage", Growth::PercentOfBase, 0, UNCAPPED},
	{"stormWingsDefenseIgnorePercent", Growth::PerLevel, 1, 50},
	{"gnollHarriersDamagePercent", Growth::PercentOfBase, 0, UNCAPPED},
	{"evasiveFlightReductionPercentPerHex", Growth::PercentOfBase, 0, 75},
	{"prismaticScreenReductionPercent", Growth::PercentOfBase, 0, 75},
	{"prismaticVanguardPhysicalDamagePercent", Growth::PercentOfBase, 0, UNCAPPED},
	{"emberbrandDamagePercent", Growth::PercentOfBase, 0, UNCAPPED},
	{"maximumHealthPercent", Growth::PercentOfBase, 0, UNCAPPED},
	{"packPursuitSpeed", Growth::PerTenLevels, 1, UNCAPPED} // Fiona: +5 Speed, +1 per 10 levels
}};

const ScaledCoefficient * scaledCoefficient(std::string_view key)
{
	for(const auto & row : scaledCoefficients)
		if(row.key == key)
			return &row;
	return nullptr;
}
}

void validateRevisedSpecialtiesSerialization(const JsonNode & development)
{
	if(!development.isStruct() || !development.Struct().contains(REVISED_ROW))
		return;
	const auto & row = development[REVISED_ROW];
	detail::fields(row, {"version", "lordOfTheCrypts", "graveProfiteer", "levelScaling", "volleyCommand", "aerialSupremacy",
		"benedictionOfArms", "pariah", "frostMantle", "quickStudy", "sermon", "forcedMarch", "wellConnected",
		"almsOfTheFaithful", "useTheGround", "elusive", "patroness", "giantSlayer", "livingRemedy", "sorceressOfEnroth",
		"brittle", "againstTheOdds", "perfectMount", "treantmoot", "forestAmbush", "hardened", "spoilsOfAlchemy",
		"practiceMakesPerfect", "spellSculptor", "wellspringOfWealth", "stormLord", "serpentsEmbraceBound", "goldStandardDiscount",
		"inexhaustibleKnowledge", "halonNullifyingShot", "spellweaver", "focusMagicSpecialty", "sageOfTheAges", "cutpurse", "sulfurSense", "kindling", "markedForTheKill", "bloodfire", "burnAway", "hellfireBattery", "defaultHeroRosterReplacements", "embalmer", "hoardedPower", "residualLife", "earthboundDrain", "eternalServitude", "unyieldingBones", "bloodScent", "soulHarvest", "ancientOathsDiscount", "goldSniffer", "runningStart", "siegeSapper", "plaguebearer", "soulBinder", "mindtap", "stonefall", "crystallizedMana", "ironAndShadow", "featheredFeint", "mutatedBrood", "toxicSting", "strongholdLevelScaling", "staffbreaker", "battleHungry", "vendetta", "strongman", "spiritTeacher", "victorsMomentum", "spoilsOfRage", "fireballPower", "marshSharpshooter", "holdout", "stoneGaze", "witheringHex", "hydraKeeper", "windWitch", "mending", "diligentStudent", "fortressLevelScaling", "confluxLevelScaling", "stormHerald", "avleesGift", "childOfFlame",
		"stonecallerGrowth", "undertowGrowth", "earthshaper", "livingInfernoGrowth",
		"risingTideGrowth", "wallOfFlame", "earthsinger", "battleTested",
		"wiseBenefactor", "ancientTomes", "goldNose"});
	detail::require(detail::integer(row["version"], 1, 1), "revised specialty version");
	validateDefaultHeroRosterReplacements(row);
	if(row.Struct().contains("levelScaling"))
	{
		const auto & scaling = row["levelScaling"];
		detail::fields(scaling, {"percentOfBasePerLevel"});
		detail::require(detail::integer(scaling["percentOfBasePerLevel"], 1, 10), "specialty level scaling");
	}
	if(row.Struct().contains("lordOfTheCrypts"))
	{
		const auto & crypts = row["lordOfTheCrypts"];
		detail::fields(crypts, {"skeletonGrowthPerLevel"});
		detail::require(detail::integer(crypts["skeletonGrowthPerLevel"], 1, 10), "Lord of the Crypts growth per level");
	}
	detail::require(!row.Struct().contains("graveProfiteer") || !row.Struct().contains("lordOfTheCrypts"),
		"Grave Profiteer replaces Lord of the Crypts");
	if(row.Struct().contains("graveProfiteer"))
	{
		const auto & profiteer = row["graveProfiteer"];
		detail::fields(profiteer, {"goldPercent", "goldPercentPerLevel", "maximumGoldPercent"});
		detail::require(detail::integer(profiteer["goldPercent"], 1, 100)
			&& detail::integer(profiteer["goldPercentPerLevel"], 0, 10)
			&& detail::integer(profiteer["maximumGoldPercent"], 1, 100)
			&& profiteer["maximumGoldPercent"].Integer() >= profiteer["goldPercent"].Integer(), "Grave Profiteer");
	}
	validateCastleSpecialtyRows(row);
	validateCastleAdventureSpecialties(row);
	validateRampartSpecialtyRows(row);
	validateAcademySpecialtyRows(row);
	validateInfernoSpecialtyRows(row);
	validateNecropolisCombatSpecialtyRows(row);
	(void)hoardedPowerRules(development);
	validateDungeonSpecialtyRows(row);
	validateStrongholdSpecialtyRows(row);
	validateFortressSpecialtyRows(row);
	validateConfluxSpecialtyRows(row);
}

bool isRetiredRevisedSpecialtyRow(std::string_view row)
{
	// Retired content: kept loadable for captures that hold it, never shipped in a new
	// capture. Each entry is described on the wiki's "Graveyard" page.
	static constexpr std::array<std::string_view, 3> retired{
		"spellweaver", // Halon, +1 Double Cast use (+2 from level 15); retired 2026-11-25 for Nullifying Shot.
		"practiceMakesPerfect", // Astral, +1% per cast up to 2% x level per spell; retired 2026-11-30 for Spell Sculptor.
		"wiseBenefactor" // Gelare, Gold for each newly learned spell; retired 2026-12-08 for Connoisseur of Ancient Tomes.
	};
	return std::ranges::find(retired, row) != retired.end();
}

bool requiresRevisedSpecialtyFormat(const JsonNode & document)
{
	const auto claims = [](const JsonNode & rules)
	{
		return rules.isStruct() && (rules.Struct().contains(REVISED_ROW) || rules.Struct().contains("spellcraftPolicyVersion")
			|| (rules["estatesPolicyVersion"].isNumber() && rules["estatesPolicyVersion"].Integer() == 2));
	};
	if(!document.isStruct())
		return false;
	if(claims(document))
		return true;
	const auto heroes = document.Struct().find("heroes");
	return heroes != document.Struct().end() && heroes->second.isStruct()
		&& ((heroes->second.Struct().contains("newHorizons") && claims(heroes->second["newHorizons"]))
			|| (heroes->second.Struct().contains("newHorizonsPerks") && claims(heroes->second["newHorizonsPerks"])));
}

bool requiresGovernorOnlyStewardFormat(const JsonNode & document)
{
	const auto claims = [](const JsonNode & rules)
	{
		if(!rules.isStruct())
			return false;
		const auto estates = rules.Struct().find("estatesPolicyVersion");
		if(estates != rules.Struct().end() && estates->second.isNumber() && estates->second.Integer() == 3)
			return true;
		const auto revised = rules.Struct().find(REVISED_ROW);
		return revised != rules.Struct().end() && revised->second.isStruct()
			&& revised->second.Struct().contains("graveProfiteer");
	};
	if(!document.isStruct())
		return false;
	if(claims(document))
		return true;
	const auto heroes = document.Struct().find("heroes");
	if(heroes == document.Struct().end() || !heroes->second.isStruct())
		return false;
	for(const auto * key : {"newHorizons", "newHorizonsPerks"})
	{
		const auto found = heroes->second.Struct().find(key);
		if(found != heroes->second.Struct().end() && claims(found->second))
			return true;
	}
	return false;
}

int GraveProfiteerRules::percentAt(int level) const
{
	const int64_t percent = goldPercent + static_cast<int64_t>(goldPercentPerLevel) * std::max(1, level);
	return static_cast<int>(std::min<int64_t>(percent, std::max(goldPercent, maximumGoldPercent)));
}

std::optional<GraveProfiteerRules> graveProfiteerRules(const JsonNode & development)
{
	const auto * row = revisedRow(development, "graveProfiteer");
	if(!row)
		return std::nullopt;
	validateRevisedSpecialtiesSerialization(development);
	return GraveProfiteerRules{static_cast<int>((*row)["goldPercent"].Integer()),
		static_cast<int>((*row)["goldPercentPerLevel"].Integer()), static_cast<int>((*row)["maximumGoldPercent"].Integer())};
}

int graveProfiteerPercent(const CGHeroInstance & hero)
{
	if(!isHero(hero, CLAVIUS))
		return 0;
	const auto rules = graveProfiteerRules(hero.getPrimaryGrowthRules());
	return rules ? rules->percentAt(static_cast<int>(hero.level)) : 0;
}

int32_t graveProfiteerGold(int percent, int64_t raisedRecruitGold)
{
	if(percent <= 0 || raisedRecruitGold <= 0)
		return 0;
	const int64_t gold = raisedRecruitGold / 100 * percent + raisedRecruitGold % 100 * percent / 100;
	return static_cast<int32_t>(std::min<int64_t>(gold, std::numeric_limits<int32_t>::max()));
}

std::optional<LordOfTheCryptsRules> lordOfTheCryptsRules(const JsonNode & development)
{
	const auto * row = revisedRow(development, "lordOfTheCrypts");
	if(!row)
		return std::nullopt;
	validateRevisedSpecialtiesSerialization(development);
	return LordOfTheCryptsRules{static_cast<int>((*row)["skeletonGrowthPerLevel"].Integer())};
}

std::optional<SpecialtyLevelScaling> specialtyLevelScaling(const JsonNode & development)
{
	const auto * row = revisedRow(development, "levelScaling");
	if(!row)
		return std::nullopt;
	validateRevisedSpecialtiesSerialization(development);
	return SpecialtyLevelScaling{static_cast<int>((*row)["percentOfBasePerLevel"].Integer())};
}

bool scalesWithLevel(std::string_view coefficient)
{
	return scaledCoefficient(coefficient) != nullptr;
}

int levelScaledOrdinaryValue(const SpecialtyLevelScaling & scaling, std::string_view coefficient, int authored, int level)
{
	const auto * row = scaledCoefficient(coefficient);
	if(!row || authored <= 0)
		return authored;
	const int64_t steps = std::max(1, level) - 1;
	const int64_t scaled = row->growth == Growth::PerLevel ? authored + steps * row->amountPerLevel
		: row->growth == Growth::PerTenLevels ? authored + std::max(0, level) / 10 * row->amountPerLevel
		: authored * (100 + steps * scaling.percentOfBasePerLevel) / 100;
	return static_cast<int>(std::min<int64_t>(scaled, std::max(authored, row->maximum)));
}

std::string levelScalingDescription(const SpecialtyLevelScaling & scaling, std::string_view coefficient)
{
	const auto * row = scaledCoefficient(coefficient);
	if(!row)
		return {};
	std::string text = row->growth == Growth::PerTenLevels
		? "This value grows by " + std::to_string(row->amountPerLevel) + " for every 10 hero levels"
		: row->growth == Growth::PerLevel
		? "This value applies at hero level 1 and grows by " + std::to_string(row->amountPerLevel) + " per further level"
		: "This value applies at hero level 1 and grows by " + std::to_string(scaling.percentOfBasePerLevel)
			+ "% of itself per further level, rounded down";
	if(row->maximum != UNCAPPED)
		text += coefficient.ends_with("BasisPoints") ? ", up to " + std::to_string(row->maximum) + " basis points"
			: coefficient.ends_with("Percent") ? ", up to " + std::to_string(row->maximum) + "%"
			: ", up to " + std::to_string(row->maximum);
	return text + ".";
}

int levelScaledOrdinaryValue(const CGHeroInstance & hero, std::string_view coefficient, int authored)
{
	if(coefficient == "maximumHealthPercent" && newHorizonsHeroes::confluxRules(&hero, "core:erdamon"))
		return newHorizonsConfluxCombat::earthshaperHealth(&hero, authored);
	if(coefficient == "undertowDefensePerAttack") return newHorizonsConfluxCombat::undertowDefense(&hero, authored);
	if(coefficient == "risingTideCreaturesPerRound") return newHorizonsConfluxCombat::risingTideGrowth(&hero, authored);
	if(!hero.getHeroType() || !ordinaryLevelScalingEnabled(hero, hero.getHeroType()->getJsonKey(), coefficient))
		return authored;
	const auto & scaling = hero.compiledDevelopment()->levelScaling;
	if(isConfluxScalingCoefficient(coefficient) && !hero.compiledDevelopment()->confluxSpecialties.levelScaling)
		return authored;
 if((coefficient == "gnollHarriersDamagePercent" || coefficient == "evasiveFlightReductionPercentPerHex")
  && !hero.compiledDevelopment()->fortressSpecialties.levelScaling) return authored;
	return scaling ? levelScaledOrdinaryValue(*scaling, coefficient, authored, static_cast<int>(hero.level)) : authored;
}

void refreshLevelScaledSpecialtyBonus(CGHeroInstance & hero)
{
	if(newHorizonsConfluxCombat::passiveBonusesScale(hero))
	{
		// The owning hero's level-up reconciles this complete creature family,
		// including generic creature-line markers, through its private refresh.
		return;
	}
	const bool bloodScentScaling = bloodScentUsesPermille(hero);
	if(!hero.compiledDevelopment()->levelScaling && !bloodScentScaling)
		return;
	if(isHero(hero, "core:ufretin") || isHero(hero, "core:jabarkas") || isHero(hero, "core:vey") || rampartPassiveBundleScales(hero) || bloodScentScaling)
	{
		// Runic Endurance, Perfect Mount and Treantmoot are passive bundles; replace them as a whole.
		const auto passive = passiveCreatureSpecialtyBonuses(hero);
		hero.removeBonuses(CSelector([&passive](const Bonus * existing)
		{
			return existing && std::ranges::any_of(passive, [existing](const auto & bonus)
			{ return existing->source == bonus->source && existing->sid == bonus->sid && existing->stacking == bonus->stacking; });
		}));
		for(const auto & bonus : passive)
			hero.addNewBonus(bonus);
		return;
	}
	const auto bonus = ordinaryCreatureSpecialtyBonus(hero);
	if(!bonus)
		return;
	const auto * identity = hero.compiledDevelopment()->ordinary(hero.getHeroTypeID(), true);
	if(!identity || !scalesWithLevel(identity->coefficient))
		return;
	hero.removeBonuses(CSelector([&bonus](const Bonus * existing)
	{
		return existing && existing->source == bonus->source && existing->sid == bonus->sid
			&& existing->stacking == bonus->stacking;
	}));
	hero.addNewBonus(bonus);
}

int levelScaledDreadCavalryPercent(const CGHeroInstance & hero, int authored)
{
	const auto & scaling = hero.compiledDevelopment()->levelScaling;
	if(!scaling || authored <= 0)
		return authored;
	const int64_t steps = std::max(1, static_cast<int>(hero.level)) - 1;
	return static_cast<int>(std::min<int64_t>(100, authored * (100 + steps * scaling->percentOfBasePerLevel) / 100));
}

int levelScaledManaLeeches(const CGHeroInstance & hero, int authored)
{
	const auto & scaling = hero.compiledDevelopment()->levelScaling;
	return scaling && authored > 0 ? authored + static_cast<int>(hero.level) / 10 : authored;
}

int lordOfTheCryptsGrowth(const CGHeroInstance & steward, const CGTownInstance & town, int level)
{
	if(!isHero(steward, CLAVIUS) || town.getFactionID() != FactionID::NECROPOLIS
		|| level < 0 || static_cast<size_t>(level) >= town.creatures.size())
		return 0;
	const CreatureID skeleton(CreatureID::decode("core:skeleton"));
	if(!vstd::contains(town.creatures[level].second, skeleton))
		return 0;
	const auto rules = lordOfTheCryptsRules(steward.getPrimaryGrowthRules());
	return rules ? rules->skeletonGrowthPerLevel * std::max(1, static_cast<int>(steward.level)) : 0;
}

bool retiresSpecialtyBonus(const CGHeroInstance & hero, const Bonus & bonus)
{
	// Revised Castle specialties replace these heroes' whole historical specialty.
	if(revisedSpecialtyRetiresHistorical(hero))
		return true;
	// Lord of the Crypts replaces Clavius's flat daily Gold.
	return bonus.type == BonusType::GENERATE_RESOURCE
		&& ((isHero(hero, CLAVIUS) && (lordOfTheCryptsRules(hero.getPrimaryGrowthRules()).has_value()
			|| graveProfiteerRules(hero.getPrimaryGrowthRules()).has_value()))
			|| hoardedPowerCap(hero).has_value());
}

bool revisedSpecialtyRetiresHistorical(const CGHeroInstance & hero)
{
	return castleSpecialtyRetiresHistorical(hero) || retiresHistoricalCastleSpecialty(hero)
		|| rampartSpecialtyRetiresHistorical(hero) || academySpecialtyRetiresHistorical(hero) || infernoSpecialtyRetiresHistorical(hero)
		|| necropolisCombatRetiresHistorical(hero) || dungeonSpecialtyRetiresHistorical(hero) || strongholdSpecialtyRetiresHistorical(hero) || fortressSpecialtyRetiresHistorical(hero) || confluxSpecialtyRetiresHistorical(hero);
}

bool benefitsFromStewardship(const CGHeroInstance & hero, const CGTownInstance & town)
{
	return lordOfTheCryptsGrowth(hero, town, 0) > 0;
}

bool resolveRevisedSpecialtyPresentation(const CHero & hero, const JsonNode & development,
	const CGHeroInstance * capturedHero, SpecialtyPresentation & result)
{
	if(resolveCastleSpecialtyPresentation(hero, development, capturedHero, result)
		|| resolveCastleAdventurePresentation(hero, development, capturedHero, result)
		|| resolveStrongholdSpecialtyPresentation(hero, development, capturedHero, result))
		return true;
	if(hero.getJsonKey() != CLAVIUS)
		return false;
	if(const auto profiteer = graveProfiteerRules(development))
	{
		result.name = "Grave Profiteer";
		result.artwork = detail::resolvedSpecialtyArtwork(CLAVIUS, detail::SpecialtyArtworkFamily::Resource, "gold");
		result.summary = "After each battle, earns Gold for the creatures his Necromancy raised.";
		result.description = "After each battle, this hero earns Gold equal to "
			+ std::to_string(profiteer->goldPercent) + "% plus " + std::to_string(profiteer->goldPercentPerLevel)
			+ " percentage point" + (profiteer->goldPercentPerLevel == 1 ? "" : "s") + " per hero level, up to "
			+ std::to_string(profiteer->maximumGoldPercent) + "%";
		if(capturedHero)
			result.description += " (currently " + std::to_string(profiteer->percentAt(static_cast<int>(capturedHero->level))) + "%)";
		result.description += ", of the normal recruit Gold cost of the creatures his Necromancy added to his army,"
			" rounded down. The Gold goes to his kingdom when the raised creatures join him.";
		return true;
	}
	const auto crypts = lordOfTheCryptsRules(development);
	if(!crypts)
		return false;
	const int perLevel = crypts->skeletonGrowthPerLevel;
	result.name = "Lord of the Crypts";
	// Borrows Galthran's Skeleton-line icon from its one binding; Clavius has no own icon for it.
	result.artwork = detail::resolvedSpecialtyArtwork("core:galthran", detail::SpecialtyArtworkFamily::Creature, "core:skeleton");
	result.creature = CreatureID(CreatureID::decode("core:skeleton"));
	result.summary = "While steward of a Necropolis town, its weekly Skeleton growth increases by "
		+ std::to_string(perLevel) + " per hero level.";
	result.description = "While this hero is steward of a Necropolis town, the town's Skeleton dwelling grows "
		+ std::to_string(perLevel) + " additional creature" + (perLevel == 1 ? "" : "s")
		+ " per week for each hero level";
	if(capturedHero)
		result.description += " (currently +" + std::to_string(perLevel * std::max(1, static_cast<int>(capturedHero->level))) + ")";
	result.description += ". Skeletons and Skeleton Warriors share this growth and are recruited at their normal price.";
	return true;
}
}
