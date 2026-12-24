/*
 * HeroPerkSlotPresentation.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroPerkSlotPresentation.h"
#include "NewHorizonsPerkAvailability.h"
#include "NewHorizonsPerkHelp.h"
#include "NewHorizonsSylvanHybridPerkIcons.h"

#include "../../lib/CSkillHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace
{
std::string tierSlotText(const newHorizonsPerkAvailability::TierSlot & slot, const std::string & skillName)
{
	newHorizonsPerkAvailability::Evaluation evaluation{slot.status, slot.reason, slot.requiredRank};
	return "Tier: " + newHorizonsPerkAvailability::tierName(slot.requiredRank)
		+ "\nStatus: " + newHorizonsPerkAvailability::statusName(slot.status)
		+ "\n" + newHorizonsPerkAvailability::explanation(evaluation, skillName);
}

std::array<std::string, 3> slotCaptions(const newHorizonsPerkAvailability::TierSlot & slot)
{
	if(slot.selectedPerk)
	{
		const auto & perkName = slot.selectedPerk->name;
		const auto spacePos = perkName.find(' ');
		if(spacePos != std::string::npos && perkName.length() > 8)
			return {"", perkName.substr(0, spacePos), perkName.substr(spacePos + 1)};
		return {perkName, "", ""};
	}
	if(slot.status == newHorizonsPerkAvailability::Status::AVAILABLE)
		return {"Available", "", ""};
	if(slot.status == newHorizonsPerkAvailability::Status::LOCKED)
		return {"Locked", "", ""};
	return {newHorizonsPerkAvailability::statusName(slot.status), "", ""};
}
}

HeroPerkSlotView heroPerkSlotView(const CGHeroInstance & hero, std::size_t skillIndex, std::size_t ability)
{
	HeroPerkSlotView view;
	if(skillIndex >= hero.secSkills.size())
		return view;
	const std::string skillId = hero.secSkills[skillIndex].first.toSkill()->getJsonKey();
	if(!newHorizonsPerkHelp::skillDefinition(&hero, skillId))
		return view;

	const auto & perkState = hero.getPerkState();
	const int skillRank = hero.getPerkSkillRank(skillId);
	const bool selectionSlots = newHorizonsPerkAvailability::usesSelectionSlots(perkState);
	const auto slot = selectionSlots
		? newHorizonsPerkAvailability::evaluateSelectionSlot(perkState, skillId, skillRank, ability)
		: newHorizonsPerkAvailability::evaluateTier(perkState, skillId, skillRank, static_cast<int>(ability + 1));
	const std::string skillName = newHorizonsPerkHelp::skillName(&hero, skillId);
	const newHorizonsPerkAvailability::Evaluation evaluation{slot.status, slot.reason, slot.requiredRank};

	view.shown = true;
	view.captions = slotCaptions(slot);
	if(slot.selectedPerk)
	{
		const auto & perk = *slot.selectedPerk;
		view.icon = newHorizonsHybridCapturedPerkIcon(perk.id, perk.name, perkState.getRules());
		view.text = newHorizonsPerkHelp::format(&hero, skillId, perk.name,
			newHorizonsPerkAvailability::tierName(slot.requiredRank), perk.description)
			+ "\n\n" + newHorizonsPerkAvailability::explanation(evaluation, skillName);
		view.hint = skillName + ": " + perk.name;
		view.details = perk.details;
	}
	else
	{
		view.text = (selectionSlots
			? "An unfilled perk slot. Each Skill permits at most three selected perks.\n"
				+ newHorizonsPerkAvailability::explanation(evaluation, skillName)
			: tierSlotText(slot, skillName))
			+ "\nClick the Skill to browse its ten perks; browsing never acquires a perk.";
		view.hint = skillName + ": " + view.captions[0];
	}
	return view;
}
