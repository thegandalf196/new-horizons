/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BeastStatusPresentation.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/BeastAbility.h"
#include "../../lib/battle/NewHorizonsBeasts.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/bonuses/Bonus.h"

namespace beastStatusPresentation
{
namespace
{
std::string plural(CreatureID type)
{
	const auto * creature = type.hasValue() ? type.toCreature() : nullptr;
	return creature ? creature->getNamePluralTranslated() : std::string("flies");
}

std::optional<Row> infested(const battle::Unit & unit)
{
	const auto records = hazardousBeasts::infestationRecords(unit);
	const int stacks = hazardousBeasts::infestingStacks(unit);
	if(stacks <= 0)
		return std::nullopt;
	std::vector<CreatureID> kinds;
	for(const auto & record : records)
		if(const auto type = record.sid.as<CreatureID>(); type.hasValue() && !vstd::contains(kinds, type))
			kinds.push_back(type);
	std::string names;
	for(size_t i = 0; i < kinds.size(); ++i)
		names += (i == 0 ? "" : i + 1 == kinds.size() ? " and " : ", ") + plural(kinds[i]);

	const auto brood = hazardousBeasts::broodType(unit);
	const auto * fly = brood.hasValue() ? brood.toCreature() : nullptr;
	const int64_t flyHealth = fly ? fly->getMaxHealth() : 0;
	const int64_t gathered = hazardousBeasts::parasitePool(unit) / 1000;
	const int64_t bleed = hazardousBeasts::leechingDamage(unit);
	const auto percent = std::to_string(hazardousBeasts::PARASITISM_POOL_PERMILLE / 10);

	Row row;
	row.image = "NH_ability_parasitism.png";
	row.text = "{Infested}\n" + std::to_string(stacks) + " of " + std::to_string(hazardousBeasts::PARASITISM_MAX_STACKS)
		+ " fly stacks";
	if(flyHealth > 0 && gathered >= flyHealth)
		row.text += "; " + std::to_string(gathered / flyHealth) + (gathered / flyHealth == 1 ? " fly hatches" : " flies hatch");
	else if(flyHealth > 0)
		row.text += "; brood " + std::to_string(gathered) + "/" + std::to_string(flyHealth) + " Health";
	if(bleed > 0)
		row.text += "; bleeds " + std::to_string(bleed);
	row.text += ".";

	row.help = "{Infested}\nInfested by " + names + " (" + std::to_string(stacks) + " of "
		+ std::to_string(hazardousBeasts::PARASITISM_MAX_STACKS) + " fly stacks). Each creature of this stack that dies gives "
		+ percent + "% of its Health per infesting stack to the brood";
	if(flyHealth > 0)
		row.help += "; " + std::to_string(gathered) + " Health is gathered, and every " + std::to_string(flyHealth)
			+ " hatches one " + (fly ? fly->getNameSingularTranslated() : std::string("fly"))
			+ " for the enemy when the next stack acts";
	row.help += ".";
	if(bleed > 0)
		row.help += " Leeching Parasites: it bleeds " + std::to_string(bleed) + " Health at each of its activations.";
	row.help += " Cure removes the infestation.";
	return row;
}

std::optional<Row> feast(const battle::Unit & unit)
{
	const int64_t health = hazardousBeasts::feast(unit) / 1000;
	if(health <= 0)
		return std::nullopt;
	Row row;
	row.image = "NH_ability_cannibalism.png";
	row.text = "{Feast}\n" + std::to_string(health) + " Health of the fallen to digest at the next activation.";
	row.help = "{Feast}\nCannibalism: the organic fallen next to this stack left " + std::to_string(health)
		+ " Health. At its next activation it heals the stack and brings back fallen creatures, up to the number that"
		  " began the battle; the rest is lost.";
	return row;
}

std::optional<Row> clutch(const battle::Unit & unit)
{
	if(!hazardousBeasts::clutchPending(unit))
		return std::nullopt;
	const int64_t count = hazardousBeasts::hatchCount(unit);
	Row row;
	row.image = "NH_ability_oviposition.png";
	row.text = "{Clutch}\n" + std::to_string(count) + (count == 1 ? " egg hatches" : " eggs hatch")
		+ " at the next activation.";
	row.help = "{Clutch}\nOviposition: this stack laid eggs while Holding. At its next activation "
		+ std::to_string(count) + " of its kind hatch beside it and fight for the rest of the battle.";
	return row;
}
}

std::string abilityState(const battle::Unit & unit, const Bonus & ability)
{
	if(ability.type != BonusType::BEAST_ABILITY || ability.hidden)
		return {};
	if(ability.subtype == beastAbility::subtypeFor(beastAbility::Ability::CAUDAL_AUTOTOMY))
		return hazardousBeasts::tailShed(unit) ? "Used this battle." : "Ready.";
	if(ability.subtype == beastAbility::subtypeFor(beastAbility::Ability::OVIPOSITION) && hazardousBeasts::laysEggs(unit))
		return "Hatched " + std::to_string(hazardousBeasts::hatched(unit)) + " of "
			+ std::to_string(hazardousBeasts::hatchLimit(unit)) + " this battle.";
	return {};
}

std::vector<Row> rows(const battle::Unit & unit)
{
	std::vector<Row> result;
	if(!unit.alive() || !unit.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return result;
	for(auto row : {infested(unit), feast(unit), clutch(unit)})
		if(row)
			result.push_back(std::move(*row));
	return result;
}
}
