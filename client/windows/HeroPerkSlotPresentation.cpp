/*
 * HeroPerkSlotPresentation.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HeroPerkSlotPresentation.h"
#include "NewHorizonsPerkAvailability.h"
#include "NewHorizonsPerkHelp.h"
#include "NewHorizonsSylvanHybridPerkIcons.h"
#include "../GameInstance.h"

#include "../../lib/CSkillHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/entities/hero/LentPerks.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

namespace
{
std::string tierSlotText(const newHorizonsPerkAvailability::TierSlot & slot, const std::string & skillName)
{
	newHorizonsPerkAvailability::Evaluation evaluation{slot.status, slot.reason, slot.requiredRank};
	return "Tier: " + newHorizonsPerkAvailability::tierName(slot.requiredRank)
		+ "\nStatus: " + newHorizonsPerkAvailability::statusName(slot.status)
		+ "\n" + newHorizonsPerkAvailability::explanation(evaluation, skillName);
}

std::array<std::string, 3> nameCaptions(const std::string & perkName)
{
	const auto spacePos = perkName.find(' ');
	if(spacePos != std::string::npos && perkName.length() > 8)
		return {"", perkName.substr(0, spacePos), perkName.substr(spacePos + 1)};
	return {perkName, "", ""};
}

/// The name above, and below it that the slot can still take a learned perk.
std::array<std::string, 3> lentCaptions(const std::string & perkName)
{
	const auto name = nameCaptions(perkName);
	const auto slotFree = LIBRARY->generaltexth->translate("new-horizons.artifact.perkSlotFree");
	return name[1].empty() ? std::array<std::string, 3>{"", name[0], slotFree} : std::array<std::string, 3>{name[2], name[1], slotFree};
}

std::array<std::string, 3> slotCaptions(const newHorizonsPerkAvailability::TierSlot & slot)
{
	if(slot.selectedPerk)
		return nameCaptions(slot.selectedPerk->name);
	if(slot.status == newHorizonsPerkAvailability::Status::AVAILABLE)
		return {"Available", "", ""};
	if(slot.status == newHorizonsPerkAvailability::Status::LOCKED)
		return {"Locked", "", ""};
	return {newHorizonsPerkAvailability::statusName(slot.status), "", ""};
}

/// The perk that an item lends, shown in the last cells that no chosen perk fills. The free cells before it
/// are the ones that the next learned perks take.
std::optional<newHorizonsHeroes::PerkDefinition> lentPerkOfCell(const CGHeroInstance & hero, const std::string & skillId, std::size_t cell)
{
	const auto & perkState = hero.getPerkState();
	const std::size_t chosen = std::ranges::count_if(perkState.getSelected(),
		[&skillId](const auto & selection) { return selection.skillId == skillId; });
	const auto lent = newHorizonsLentPerks::workingOf(hero, skillId);
	const std::size_t slots = newHorizonsHeroes::PERK_MAX_PERKS_PER_SKILL;
	const std::size_t first = chosen + lent.size() < slots ? slots - lent.size() : chosen;
	if(cell < first || cell >= slots || cell - first >= lent.size())
		return std::nullopt;
	return perkState.findPerk(skillId, lent[cell - first]);
}
}

std::string lentPerkLook::explanation(const CGHeroInstance & hero, const std::string & perkId)
{
	const auto item = newHorizonsLentPerks::lendingItem(hero, perkId);
	MetaString text;
	text.appendTextID(item.hasValue() ? "new-horizons.artifact.perkLentBy" : "new-horizons.artifact.perkLent");
	if(item.hasValue())
		text.replaceName(item);
	text.appendRawString(" ");
	text.appendTextID("new-horizons.artifact.perkLentCell");
	return text.toString(&GAME->translator());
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
	else if(const auto lent = selectionSlots ? lentPerkOfCell(hero, skillId, ability) : std::nullopt)
	{
		view.lent = true;
		view.captions = lentCaptions(lent->name);
		view.icon = newHorizonsHybridCapturedPerkIcon(lent->id, lent->name, perkState.getRules());
		view.text = newHorizonsPerkHelp::format(&hero, skillId, lent->name,
			newHorizonsPerkHelp::tierName(lent->requiredRank), lent->description)
			+ "\n\n" + lentPerkLook::explanation(hero, lent->id);
		view.hint = skillName + ": " + lent->name;
		view.details = lent->details;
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
