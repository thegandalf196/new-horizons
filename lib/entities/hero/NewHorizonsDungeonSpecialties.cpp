/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsDungeonSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsRuleValidation.h"
#include "NewHorizonsLevelScaledRows.h"
#include "CHero.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../nativeRules/CompiledDevelopmentRules.h"
#include "../../spells/CSpell.h"

namespace newHorizonsHeroes
{
namespace
{
void dungeonValues(const JsonNode & row, const char * key,
	std::initializer_list<std::string_view> fields, int maximum)
{
	if(!row.Struct().contains(key)) return;
	const auto & child = row[key];
	detail::fields(child, fields);
	for(const auto field : fields)
		detail::require(detail::integer(child[std::string(field)], 1, maximum), "Dungeon specialty value");
}
int dungeonLevel(const CGHeroInstance * hero)
{
	return hero ? std::max(1, static_cast<int>(hero->level)) : 1;
}
}
bool requiresDungeonSpecialtyFormat(const JsonNode & document)
{
	const auto claims = [](const JsonNode & rules)
	{
		if(!rules.isStruct()) return false;
		if(rules.Struct().contains("startingSkills") && rules["startingSkills"].isStruct())
		{
			const auto & starts = rules["startingSkills"];
			if(starts.Struct().contains("startingBookReplacements") && starts["startingBookReplacements"].isStruct())
				for(const auto * key : {"core:alamar", "core:jeddite", "core:deemer"})
					if(starts["startingBookReplacements"].Struct().contains(key)) return true;
		}
		if(!rules.Struct().contains("revisedSpecialties")) return false;
		const auto & row = rules["revisedSpecialties"];
		if(!row.isStruct()) return false;
		for(const auto * key : {"goldSniffer", "runningStart", "siegeSapper", "plaguebearer", "soulBinder",
			"mindtap", "stonefall", "crystallizedMana", "ironAndShadow", "featheredFeint", "mutatedBrood", "toxicSting"})
			if(row.Struct().contains(key)) return true;
		return false;
	};
	if(claims(document)) return true;
	if(!document.isStruct() || !document.Struct().contains("heroes")) return false;
	const auto & heroes = document["heroes"];
	if(!heroes.isStruct()) return false;
	for(const auto * key : {"newHorizons", "newHorizonsPerks"})
	{
		const auto found = heroes.Struct().find(key);
		if(found != heroes.Struct().end() && claims(found->second)) return true;
	}
	return false;
}
void validateDungeonSpecialtyRows(const JsonNode & row)
{
	dungeonValues(row, "featheredFeint", {"attacks", "levelsPerAdditionalAttack", "maximumAttacks"}, 100);
	dungeonValues(row, "mutatedBrood", {"attackDefense", "levelsPerAdditionalPoint", "maximumAttackDefense", "reach"}, 100);
	dungeonValues(row, "toxicSting", {"baseChancePercent", "chancePercentPerLevel", "maximumChancePercent"}, 100);
	dungeonValues(row, "goldSniffer", {"goldBonusPercent", "goldBonusBasisPointsPerLevel",
		"maximumGoldBonusPercent", "otherResources", "levelsPerAdditionalResource"}, 1000);
	dungeonValues(row, "runningStart", {"movementStepPercent", "speedPerStep", "initiativePerStepPercent",
		"initiativePerStepBasisPointsPerLevel", "maximumInitiativePerStepPercent"}, 100);
	dungeonValues(row, "plaguebearer", {"damagePercentPerLevel", "maximumDamagePercent"}, 100);
	dungeonValues(row, "soulBinder", {"levelsPerVictim", "echoPercentPerLevel", "maximumEchoPercent"}, 100);
	dungeonValues(row, "stonefall", {"damagePercentPerLevel", "maximumDamagePercent", "meteorShowerLevel"}, 100);
	dungeonValues(row, "crystallizedMana", {"manaPerCrystalPermille", "manaReductionPermillePerLevel",
		"minimumManaPerCrystalPermille", "maximumCrystal"}, 100000);
	for(const auto & [key, base, cap] : std::array<std::array<const char *, 3>, 3>{{
		{"featheredFeint", "attacks", "maximumAttacks"},
		{"mutatedBrood", "attackDefense", "maximumAttackDefense"},
		{"toxicSting", "baseChancePercent", "maximumChancePercent"}}})
		if(row.Struct().contains(key))
			detail::require(row[key][cap].Integer() >= row[key][base].Integer(), "Dungeon creature specialty cap");
	if(row.Struct().contains("mutatedBrood"))
		detail::require(detail::integer(row["mutatedBrood"]["reach"], 2, 2), "Mutated Brood reach");
	if(row.Struct().contains("goldSniffer"))
	{
		const auto & child = row["goldSniffer"];
		detail::require(child["maximumGoldBonusPercent"].Integer() <= 100
			&& child["maximumGoldBonusPercent"].Integer() >= child["goldBonusPercent"].Integer(), "Gold Sniffer cap");
	}
	if(row.Struct().contains("runningStart"))
	{
		const auto & child = row["runningStart"];
		detail::require(child["maximumInitiativePerStepPercent"].Integer() >= child["initiativePerStepPercent"].Integer(),
			"Running Start cap");
	}
	if(row.Struct().contains("crystallizedMana"))
	{
		const auto & child = row["crystallizedMana"];
		detail::require(child["minimumManaPerCrystalPermille"].Integer() <= child["manaPerCrystalPermille"].Integer()
			&& child["maximumCrystal"].Integer() <= 100, "Crystallized Mana threshold and cap");
	}
	if(row.Struct().contains("mindtap"))
	{
		const auto & child = row["mindtap"];
		detail::fields(child, {"manaPermille", "manaPermillePerLevel", "maximumManaPermille"});
		detail::requireScaledRow(child, "manaPermille", "manaPermillePerLevel", "maximumManaPermille", 1000, "Mindtap Mana");
	}
	if(row.Struct().contains("ironAndShadow"))
	{
		const auto & child = row["ironAndShadow"];
		detail::fields(child, {"damagePercent", "damagePercentPerLevel", "maximumDamagePercent"});
		detail::requireScaledRow(child, "damagePercent", "damagePercentPerLevel", "maximumDamagePercent", 100, "Iron and Shadow damage");
	}
	if(row.Struct().contains("siegeSapper"))
	{
		const auto & child = row["siegeSapper"];
		detail::fields(child, {"defenseIgnorePercent", "defenseIgnorePercentPerLevel", "maximumDefenseIgnorePercent",
			"maximumCombinedDefenseIgnorePercent", "structuralDamagePercent", "structuralDamagePercentPerLevel",
			"maximumStructuralDamagePercent"});
		detail::requireScaledRow(child, "defenseIgnorePercent", "defenseIgnorePercentPerLevel", "maximumDefenseIgnorePercent", 75, "Siege Sapper defense");
		detail::requireScaledRow(child, "structuralDamagePercent", "structuralDamagePercentPerLevel", "maximumStructuralDamagePercent", 100, "Siege Sapper structures");
		detail::require(detail::integer(child["maximumCombinedDefenseIgnorePercent"], 1, 75)
			&& child["maximumCombinedDefenseIgnorePercent"].Integer() >= child["maximumDefenseIgnorePercent"].Integer(),
			"Siege Sapper combined defense cap");
	}
}
DungeonSpecialtyRules dungeonSpecialtyRules(const JsonNode & development)
{
	DungeonSpecialtyRules result;
	if(!usesRules(development) || !development.Struct().contains("revisedSpecialties")) return result;
	const auto & row = development["revisedSpecialties"];
	validateDungeonSpecialtyRows(row);
	const auto value = [&](const char * key, const char * field) { return static_cast<int>(row[key][field].Integer()); };
	if(row.Struct().contains("featheredFeint"))
		result.featheredFeint = FeatheredFeintRules{value("featheredFeint", "attacks"), value("featheredFeint", "levelsPerAdditionalAttack"), value("featheredFeint", "maximumAttacks")};
	if(row.Struct().contains("mutatedBrood"))
		result.mutatedBrood = MutatedBroodRules{value("mutatedBrood", "attackDefense"), value("mutatedBrood", "levelsPerAdditionalPoint"), value("mutatedBrood", "maximumAttackDefense"), value("mutatedBrood", "reach")};
	if(row.Struct().contains("toxicSting"))
		result.toxicSting = ToxicStingRules{value("toxicSting", "baseChancePercent"), value("toxicSting", "chancePercentPerLevel"), value("toxicSting", "maximumChancePercent")};
	if(row.Struct().contains("goldSniffer"))
		result.goldSniffer = GoldSnifferRules{value("goldSniffer", "goldBonusPercent"), value("goldSniffer", "goldBonusBasisPointsPerLevel"),
			value("goldSniffer", "maximumGoldBonusPercent"), value("goldSniffer", "otherResources"), value("goldSniffer", "levelsPerAdditionalResource")};
	if(row.Struct().contains("runningStart"))
		result.runningStart = RunningStartRules{value("runningStart", "movementStepPercent"), value("runningStart", "speedPerStep"),
			value("runningStart", "initiativePerStepPercent"), value("runningStart", "initiativePerStepBasisPointsPerLevel"), value("runningStart", "maximumInitiativePerStepPercent")};
	if(row.Struct().contains("siegeSapper"))
		result.siegeSapper = SiegeSapperRules{detail::scaledRow(row["siegeSapper"], "defenseIgnorePercent", "defenseIgnorePercentPerLevel", "maximumDefenseIgnorePercent"),
			value("siegeSapper", "maximumCombinedDefenseIgnorePercent"),
			detail::scaledRow(row["siegeSapper"], "structuralDamagePercent", "structuralDamagePercentPerLevel", "maximumStructuralDamagePercent")};
	if(row.Struct().contains("plaguebearer"))
		result.plaguebearer = PlaguebearerRules{value("plaguebearer", "damagePercentPerLevel"), value("plaguebearer", "maximumDamagePercent")};
	if(row.Struct().contains("soulBinder"))
		result.soulBinder = SoulBinderRules{value("soulBinder", "levelsPerVictim"), value("soulBinder", "echoPercentPerLevel"), value("soulBinder", "maximumEchoPercent")};
	if(row.Struct().contains("stonefall"))
		result.stonefall = StonefallRules{value("stonefall", "damagePercentPerLevel"), value("stonefall", "maximumDamagePercent"), value("stonefall", "meteorShowerLevel")};
	if(row.Struct().contains("crystallizedMana"))
		result.crystallizedMana = CrystallizedManaRules{value("crystallizedMana", "manaPerCrystalPermille"), value("crystallizedMana", "manaReductionPermillePerLevel"),
			value("crystallizedMana", "minimumManaPerCrystalPermille"), value("crystallizedMana", "maximumCrystal")};
	if(row.Struct().contains("mindtap"))
		result.mindtapManaPermille = detail::scaledRow(row["mindtap"], "manaPermille", "manaPermillePerLevel", "maximumManaPermille");
	if(row.Struct().contains("ironAndShadow"))
		result.ironAndShadow = detail::scaledRow(row["ironAndShadow"], "damagePercent", "damagePercentPerLevel", "maximumDamagePercent");
	return result;
}
const DungeonSpecialtyRules * dungeonRules(const CGHeroInstance * hero, const char * key)
{
	return hero && hero->getHeroType() && hero->getHeroType()->getJsonKey() == key && hero->compiledDevelopment()
		? &hero->compiledDevelopment()->dungeonSpecialties : nullptr;
}
int plaguebearerDamagePercent(const CGHeroInstance * hero)
{
	const auto * rules = dungeonRules(hero, "core:alamar");
	return rules && rules->plaguebearer ? std::min(rules->plaguebearer->maximumDamagePercent,
		dungeonLevel(hero) * rules->plaguebearer->damagePercentPerLevel) : 0;
}
int soulBinderAdditionalVictims(const CGHeroInstance * hero)
{
	const auto * rules = dungeonRules(hero, "core:jeddite");
	return rules && rules->soulBinder ? dungeonLevel(hero) / rules->soulBinder->levelsPerVictim : 0;
}
int soulBinderEchoPercent(const CGHeroInstance * hero)
{
	const auto * rules = dungeonRules(hero, "core:jeddite");
	return rules && rules->soulBinder ? std::min(rules->soulBinder->maximumEchoPercent,
		dungeonLevel(hero) * rules->soulBinder->echoPercentPerLevel) : 0;
}
int mindtapManaPermille(const CGHeroInstance * hero)
{
	const auto * rules = dungeonRules(hero, "core:geon");
	return rules && rules->mindtapManaPermille ? rules->mindtapManaPermille->at(dungeonLevel(hero)) : 0;
}
int stonefallDamagePercent(const CGHeroInstance * hero)
{
	const auto * rules = dungeonRules(hero, "core:deemer");
	return rules && rules->stonefall ? std::min(rules->stonefall->maximumDamagePercent,
		dungeonLevel(hero) * rules->stonefall->damagePercentPerLevel) : 0;
}
bool isStonefallSpell(SpellID spell)
{
	return spell == SpellID::LAND_MINE || spell == SpellID::METEOR_SHOWER;
}
void learnStonefallSpells(CGHeroInstance & hero)
{
	const auto * rules = dungeonRules(&hero, "core:deemer");
	if(rules && rules->stonefall && dungeonLevel(&hero) >= rules->stonefall->meteorShowerLevel)
		hero.addSpellToSpellbook(SpellID::METEOR_SHOWER);
}
bool stonefallAllowsSpell(const CGHeroInstance & hero, SpellID spell)
{
	const auto * rules = dungeonRules(&hero, "core:deemer");
	return rules && rules->stonefall && spell == SpellID::METEOR_SHOWER
		&& dungeonLevel(&hero) >= rules->stonefall->meteorShowerLevel;
}
int crystallizedManaCrystal(const CGHeroInstance * hero, int64_t netManaSpent)
{
	const auto * rules = dungeonRules(hero, "core:sephinroth");
	if(!rules || !rules->crystallizedMana || netManaSpent <= 0) return 0;
	const auto & row = *rules->crystallizedMana;
	const int64_t threshold = std::max<int64_t>(row.minimumManaPerCrystalPermille,
		row.manaPerCrystalPermille - static_cast<int64_t>(dungeonLevel(hero) - 1) * row.manaReductionPermillePerLevel);
	return static_cast<int>(std::min<int64_t>(row.maximumCrystal,
		std::min<int64_t>(netManaSpent, threshold * row.maximumCrystal) * 1000 / threshold));
}
int ironAndShadowDamagePercent(const CGHeroInstance * hero)
{
	const auto * rules = dungeonRules(hero, "core:darkstorn");
	return rules && rules->ironAndShadow ? rules->ironAndShadow->at(dungeonLevel(hero)) : 0;
}
bool dungeonSpecialtyRetiresHistorical(const CGHeroInstance & hero)
{
	if(!hero.getHeroType() || !hero.compiledDevelopment()) return false;
	const auto key = hero.getHeroType()->getJsonKey();
	const auto & rules = hero.compiledDevelopment()->dungeonSpecialties;
	return (key == "core:lorelei" && rules.featheredFeint) || (key == "core:ajit" && rules.mutatedBrood)
		|| (key == "core:synca" && rules.toxicSting)
		|| (key == "core:damacon" && rules.goldSniffer) || (key == "core:gunnar" && rules.runningStart)
		|| (key == "core:alamar" && rules.plaguebearer) || (key == "core:jeddite" && rules.soulBinder)
		|| (key == "core:geon" && rules.mindtapManaPermille) || (key == "core:deemer" && rules.stonefall)
		|| (key == "core:sephinroth" && rules.crystallizedMana) || (key == "core:darkstorn" && rules.ironAndShadow);
}
}
