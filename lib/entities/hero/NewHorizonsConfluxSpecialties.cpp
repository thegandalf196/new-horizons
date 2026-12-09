/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsConfluxSpecialties.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsRuleValidation.h"
#include "NewHorizonsLevelScaledRows.h"
#include "CHero.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../nativeRules/CompiledDevelopmentRules.h"
namespace newHorizonsHeroes
{
namespace
{
void confluxFields(const JsonNode & row, const char * key, std::initializer_list<std::string_view> fields)
{
	if(!row.Struct().contains(key)) return;
	const auto & child = row[key];
	detail::fields(child, fields);
	for(const auto field : fields)
		detail::require(detail::integer(child[std::string(field)], 1, 10000), "Conflux specialty coefficient");
}
std::optional<AncientTomesRules> ancientTomesRow(const JsonNode & row)
{
	if(!row.Struct().contains("ancientTomes"))
		return std::nullopt;
	const auto & child = row["ancientTomes"];
	return AncientTomesRules{static_cast<int>(child["basePercent"].Integer()),
		static_cast<int>(child["percentPerLevel"].Integer()), static_cast<int>(child["maximumPercent"].Integer())};
}
}
void validateConfluxSpecialtyRows(const JsonNode & row)
{
	if(row.Struct().contains("confluxLevelScaling"))
	{
		detail::fields(row["confluxLevelScaling"], {"enabled"});
		detail::require(row["confluxLevelScaling"]["enabled"].isBool() && row["confluxLevelScaling"]["enabled"].Bool(),
			"Conflux level scaling");
	}
	if(row.Struct().contains("stormHerald"))
	{
		// Historical captures carry the 12 Air Elemental shots; current Air Elementals shoot natively.
		const auto & herald = row["stormHerald"];
		detail::fields(herald, {"shots", "jumps", "levelsPerAdditionalJump", "maximumJumps"});
		for(const auto * field : {"jumps", "levelsPerAdditionalJump", "maximumJumps"})
			detail::require(detail::integer(herald[field], 1, 10000), "Conflux specialty coefficient");
		detail::require(!herald.Struct().contains("shots") || detail::integer(herald["shots"], 1, 10000),
			"Conflux specialty coefficient");
	}
	confluxFields(row, "avleesGift", {
		"baseProtectionPercent", "protectionPercentPerLevel", "maximumProtectionPercent",
		"retaliations", "levelsPerAdditionalRetaliation", "maximumRetaliations",
		"speed", "damagePercent", "percentOfBasePerLevel"
	});
	confluxFields(row, "childOfFlame", {"firebirdRebirthPercent", "phoenixBonusPercentPerLevel", "maximumPhoenixBonusPercent"});
	confluxFields(row, "stonecallerGrowth", {"damagePercentPerLevel", "maximumDamagePercent"});
	confluxFields(row, "undertowGrowth", {"defensePerHit", "increasedDefensePerHit", "increasedLevel"});
	confluxFields(row, "earthshaper", {"healthPercent", "defense", "percentOfBasePerLevel"});
	confluxFields(row, "livingInfernoGrowth", {"percentOfBasePerLevel"});
	confluxFields(row, "risingTideGrowth", {"creaturesPerRound", "levelsPerAdditionalCreature"});
	confluxFields(row, "wallOfFlame", {"damagePercentPerLevel", "maximumDamagePercent", "extraRounds"});
	confluxFields(row, "earthsinger", {
		"potencyPercentPerLevel", "maximumPotencyPercent", "quicksandHoldRounds",
		"levelsPerAdditionalHoldRound", "maximumQuicksandHoldRounds"
	});
	confluxFields(row, "battleTested", {"spellPowerPerVictory", "maximumSpellPowerPerLevel"});
	confluxFields(row, "wiseBenefactor", {"goldPerSpellLevel", "goldBonusPercentPerLevel"});
	if(row.Struct().contains("ancientTomes"))
	{
		// The House of Wisdom never discounts a scroll by more than 90%.
		const auto & child = row["ancientTomes"];
		detail::fields(child, {"basePercent", "percentPerLevel", "maximumPercent"});
		detail::require(detail::integer(child["basePercent"], 0, 90) && detail::integer(child["percentPerLevel"], 0, 90)
			&& detail::integer(child["maximumPercent"], 1, 90)
			&& child["maximumPercent"].Integer() >= child["basePercent"].Integer(), "Connoisseur of Ancient Tomes");
	}
	if(row.Struct().contains("goldNose"))
	{
		const auto & child = row["goldNose"];
		detail::fields(child, {"baseGoldBonusPermille", "goldBonusPermillePerLevel", "maximumGoldBonusPermille"});
		detail::requireScaledRow(child, "baseGoldBonusPermille", "goldBonusPermillePerLevel", "maximumGoldBonusPermille", 1000, "Gold Nose");
	}
	if(row.Struct().contains("stormHerald"))
		detail::require(row["stormHerald"]["maximumJumps"].Integer() <= 3, "Storm Herald jump cap");
	if(row.Struct().contains("avleesGift"))
		detail::require(row["avleesGift"]["maximumProtectionPercent"].Integer() <= 75, "Avlee protection cap");
	if(row.Struct().contains("childOfFlame"))
		detail::require(row["childOfFlame"]["firebirdRebirthPercent"].Integer() <= 100
			&& row["childOfFlame"]["maximumPhoenixBonusPercent"].Integer() <= 80, "Child of Flame rebirth cap");
}

namespace
{
/// Historical captures carry `shots`; current rows omit it (0: native Air Elemental shooting).
StormHeraldRules stormHeraldRules(const JsonNode & herald)
{
	const auto value = [&herald](const char * key) { return static_cast<int>(herald[key].Integer()); };
	return {herald.Struct().contains("shots") ? value("shots") : 0,
		value("jumps"), value("levelsPerAdditionalJump"), value("maximumJumps")};
}
}

ConfluxSpecialtyRules confluxSpecialtyRules(const JsonNode & development)
{
	ConfluxSpecialtyRules result;
	if(!usesRules(development) || !development.Struct().contains("revisedSpecialties")) return result;
	const auto & row = development["revisedSpecialties"];
	validateConfluxSpecialtyRows(row);
	result.levelScaling = row.Struct().contains("confluxLevelScaling");
	if(row.Struct().contains("stormHerald"))
		result.stormHerald = stormHeraldRules(row["stormHerald"]);
	if(row.Struct().contains("avleesGift"))
		result.avleesGift = AvleesGiftRules{
			static_cast<int>(row["avleesGift"]["baseProtectionPercent"].Integer()),
			static_cast<int>(row["avleesGift"]["protectionPercentPerLevel"].Integer()),
			static_cast<int>(row["avleesGift"]["maximumProtectionPercent"].Integer()),
			static_cast<int>(row["avleesGift"]["retaliations"].Integer()),
			static_cast<int>(row["avleesGift"]["levelsPerAdditionalRetaliation"].Integer()),
			static_cast<int>(row["avleesGift"]["maximumRetaliations"].Integer()),
			static_cast<int>(row["avleesGift"]["speed"].Integer()),
			static_cast<int>(row["avleesGift"]["damagePercent"].Integer()),
			static_cast<int>(row["avleesGift"]["percentOfBasePerLevel"].Integer()),
		};
	if(row.Struct().contains("childOfFlame"))
		result.childOfFlame = ChildOfFlameRules{
			static_cast<int>(row["childOfFlame"]["firebirdRebirthPercent"].Integer()),
			static_cast<int>(row["childOfFlame"]["phoenixBonusPercentPerLevel"].Integer()),
			static_cast<int>(row["childOfFlame"]["maximumPhoenixBonusPercent"].Integer()),
		};
	if(row.Struct().contains("stonecallerGrowth"))
		result.stonecallerGrowth = StonecallerGrowthRules{
			static_cast<int>(row["stonecallerGrowth"]["damagePercentPerLevel"].Integer()),
			static_cast<int>(row["stonecallerGrowth"]["maximumDamagePercent"].Integer()),
		};
	if(row.Struct().contains("undertowGrowth"))
		result.undertowGrowth = UndertowGrowthRules{
			static_cast<int>(row["undertowGrowth"]["defensePerHit"].Integer()),
			static_cast<int>(row["undertowGrowth"]["increasedDefensePerHit"].Integer()),
			static_cast<int>(row["undertowGrowth"]["increasedLevel"].Integer()),
		};
	if(row.Struct().contains("earthshaper"))
		result.earthshaper = EarthshaperRules{
			static_cast<int>(row["earthshaper"]["healthPercent"].Integer()),
			static_cast<int>(row["earthshaper"]["defense"].Integer()),
			static_cast<int>(row["earthshaper"]["percentOfBasePerLevel"].Integer()),
		};
	if(row.Struct().contains("livingInfernoGrowth"))
		result.livingInfernoGrowth = LivingInfernoGrowthRules{
			static_cast<int>(row["livingInfernoGrowth"]["percentOfBasePerLevel"].Integer()),
		};
	if(row.Struct().contains("risingTideGrowth"))
		result.risingTideGrowth = RisingTideGrowthRules{
			static_cast<int>(row["risingTideGrowth"]["creaturesPerRound"].Integer()),
			static_cast<int>(row["risingTideGrowth"]["levelsPerAdditionalCreature"].Integer()),
		};
	if(row.Struct().contains("wallOfFlame"))
		result.wallOfFlame = WallOfFlameRules{
			static_cast<int>(row["wallOfFlame"]["damagePercentPerLevel"].Integer()),
			static_cast<int>(row["wallOfFlame"]["maximumDamagePercent"].Integer()),
			static_cast<int>(row["wallOfFlame"]["extraRounds"].Integer()),
		};
	if(row.Struct().contains("earthsinger"))
		result.earthsinger = EarthsingerRules{
			static_cast<int>(row["earthsinger"]["potencyPercentPerLevel"].Integer()),
			static_cast<int>(row["earthsinger"]["maximumPotencyPercent"].Integer()),
			static_cast<int>(row["earthsinger"]["quicksandHoldRounds"].Integer()),
			static_cast<int>(row["earthsinger"]["levelsPerAdditionalHoldRound"].Integer()),
			static_cast<int>(row["earthsinger"]["maximumQuicksandHoldRounds"].Integer()),
		};
	if(row.Struct().contains("battleTested"))
		result.battleTested = BattleTestedRules{
			static_cast<int>(row["battleTested"]["spellPowerPerVictory"].Integer()),
			static_cast<int>(row["battleTested"]["maximumSpellPowerPerLevel"].Integer()),
		};
	if(row.Struct().contains("wiseBenefactor")) // Retired; a capture that holds it keeps playing it.
		result.wiseBenefactor = WiseBenefactorRules{static_cast<int>(row["wiseBenefactor"]["goldPerSpellLevel"].Integer()),
			static_cast<int>(row["wiseBenefactor"]["goldBonusPercentPerLevel"].Integer())};
	result.ancientTomes = ancientTomesRow(row);
	if(row.Struct().contains("goldNose"))
		result.goldNose = detail::scaledRow(row["goldNose"], "baseGoldBonusPermille", "goldBonusPermillePerLevel", "maximumGoldBonusPermille");
	return result;
}
int AncientTomesRules::at(int level) const
{
	return static_cast<int>(std::min<int64_t>(maximumPercent, basePercent + int64_t{percentPerLevel} * std::max(1, level)));
}
const ConfluxSpecialtyRules * confluxRules(const CGHeroInstance * hero, const char * key)
{
	return hero && hero->getHeroType() && hero->getHeroType()->getJsonKey() == key && hero->compiledDevelopment()
		? &hero->compiledDevelopment()->confluxSpecialties : nullptr;
}
bool confluxSpecialtyRetiresHistorical(const CGHeroInstance & hero)
{
	if(const auto * row = confluxRules(&hero, "core:ciele"); row && row->avleesGift) return true;
	if(const auto * row = confluxRules(&hero, "core:inteus"); row && row->childOfFlame) return true;
	if(const auto * row = confluxRules(&hero, "core:aenain"); row && row->stormHerald) return true;
	if(const auto * row = confluxRules(&hero, "core:luna"); row && row->wallOfFlame) return true;
	if(const auto * row = confluxRules(&hero, "core:labetha"); row && row->earthsinger) return true;
	if(const auto * row = confluxRules(&hero, "core:brissa"); row && row->battleTested) return true;
	if(const auto * row = confluxRules(&hero, "core:gelare"); row && (row->wiseBenefactor || row->ancientTomes)) return true;
	if(const auto * row = confluxRules(&hero, "core:grindan"); row && row->goldNose) return true;
	return false;
}
bool isConfluxScalingCoefficient(std::string_view coefficient)
{
	return coefficient == "prismaticScreenReductionPercent"
		|| coefficient == "emberbrandDamagePercent"
		|| coefficient == "prismaticVanguardPhysicalDamagePercent";
}
bool requiresConfluxSpecialtyFormat(const JsonNode & document)
{
	if(!document.isStruct()) return false;
	const auto claims = [](const JsonNode & rules)
	{
		const auto starts = rules.Struct().find("startingSkills");
		if(starts != rules.Struct().end() && starts->second.isStruct())
		{
			const auto books = starts->second.Struct().find("startingBookReplacements");
			if(books != starts->second.Struct().end() && books->second.isStruct())
				for(const auto * key : {"core:brissa", "core:ciele", "core:labetha", "core:inteus", "core:aenain", "core:kalt"})
					if(books->second.Struct().contains(key)) return true;
		}
		const auto found = rules.Struct().find("revisedSpecialties");
		if(found == rules.Struct().end() || !found->second.isStruct()) return false;
		for(const auto * key : {
			"stormHerald", "avleesGift", "childOfFlame", "stonecallerGrowth",
			"undertowGrowth", "earthshaper", "livingInfernoGrowth", "risingTideGrowth",
			"wallOfFlame", "earthsinger", "battleTested", "wiseBenefactor",
			"ancientTomes", "goldNose", "confluxLevelScaling"
		})
			if(found->second.Struct().contains(key)) return true;
		return false;
	};
	if(claims(document)) return true;
	const auto heroes = document.Struct().find("heroes");
	if(heroes == document.Struct().end() || !heroes->second.isStruct()) return false;
	for(const auto * key : {"newHorizons", "newHorizonsPerks"})
	{
		const auto found = heroes->second.Struct().find(key);
		if(found != heroes->second.Struct().end() && found->second.isStruct() && claims(found->second)) return true;
	}
	return false;
}
}
