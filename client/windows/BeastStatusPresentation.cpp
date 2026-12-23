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
	if(ability.subtype == beastAbility::subtypeFor(beastAbility::Ability::CANNIBALISM))
	{
		const auto hunger = hazardousBeasts::hunger(unit);
		return hunger > 0 ? "Hungry: " + std::to_string(hunger) + " Health to regain." : "At full strength: nothing to regain.";
	}
	if(ability.subtype == beastAbility::subtypeFor(beastAbility::Ability::CAUDAL_AUTOTOMY))
		return hazardousBeasts::tailShed(unit) ? "Used this battle." : "Ready.";
	if(ability.subtype == beastAbility::subtypeFor(beastAbility::Ability::OVIPOSITION) && hazardousBeasts::laysEggs(unit))
	{
		if(hazardousBeasts::hatchLimit(unit) <= 0)
			return "Too few to breed: needs at least " + std::to_string(hazardousBeasts::smallestBreedingStack(unit)) + " "
				+ plural(unit.creatureId()) + " at the start of battle.";
		return "Hatched " + std::to_string(hazardousBeasts::hatched(unit)) + " of "
			+ std::to_string(hazardousBeasts::hatchLimit(unit)) + " this battle.";
	}
	return {};
}

std::vector<Row> rows(const battle::Unit & unit)
{
	std::vector<Row> result;
	if(!unit.alive() || !unit.mayHaveBonusType(BonusType::BEAST_ABILITY))
		return result;
	for(auto row : {infested(unit), clutch(unit)})
		if(row)
			result.push_back(std::move(*row));
	return result;
}

std::string devourText(const battle::Unit & gnolls, const battle::Unit & corpse)
{
	const auto gain = hazardousBeasts::devourGain(gnolls, corpse);
	std::string text = "Devour " + plural(corpse.creatureId()) + ": restores " + std::to_string(gain.health) + " Health";
	if(gain.returned > 0)
	{
		const auto * creature = gnolls.creatureId().toCreature();
		const std::string name = !creature ? std::string("Gnolls") : gain.returned == 1
			? creature->getNameSingularTranslated() : creature->getNamePluralTranslated();
		text += ", " + std::to_string(gain.returned) + " " + name + (gain.returned == 1 ? " returns" : " return");
	}
	return text;
}
}
