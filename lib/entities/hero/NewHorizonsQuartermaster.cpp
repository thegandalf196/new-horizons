/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsQuartermaster.h"
#include "CompiledPerkCatalogue.h"
#include "NewHorizonsCapabilityRules.h"
#include "NewHorizonsPerkRules.h"
#include "NewHorizonsPerkState.h"
#include "../artifact/CArtifact.h"
#include "../../GameLibrary.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../modding/IdentifierStorage.h"
#include "../../modding/ModScope.h"
#include <algorithm>

namespace newHorizonsQuartermaster
{
namespace
{
constexpr const char * QUARTERMASTER_SKILL_ID = "new-horizons:quartermaster";
constexpr const char * QUARTERMASTER_LEGACY_SKILL_ID = "new-horizons:warMachines";
struct QuartermasterPerkNames
{
	const char * current;
	const char * legacy;
};
constexpr std::array<QuartermasterPerkNames, static_cast<size_t>(Perk::Count)> QUARTERMASTER_PERK_NAMES{{
	// Kept identifiers: each now names the perk at its tier position (see Perk).
	{"new-horizons:quartermaster.surgeon", "new-horizons:warMachines.surgeon"},
	{"new-horizons:quartermaster.swiftOrderlies", nullptr},
	{"new-horizons:quartermaster.reinforcedPavilion", nullptr},
	{"new-horizons:quartermaster.wellStocked", nullptr},
	{"new-horizons:quartermaster.battlefieldMedic", "new-horizons:warMachines.battlefieldMedic"},
	{"new-horizons:quartermaster.fieldWorkshop", "new-horizons:warMachines.fieldWorkshop"},
	{"new-horizons:quartermaster.readyReserves", "new-horizons:warMachines.quartermaster"},
	{"new-horizons:quartermaster.forager", nullptr},
	{"new-horizons:quartermaster.triage", "new-horizons:warMachines.triage"},
	{"new-horizons:quartermaster.supplyLine", nullptr},
}};
}

const char * perkId(Perk perk)
{
	return QUARTERMASTER_PERK_NAMES.at(static_cast<size_t>(perk)).current;
}

const char * legacyWarMachinesPerkId(Perk perk)
{
	return QUARTERMASTER_PERK_NAMES.at(static_cast<size_t>(perk)).legacy;
}

bool usesSupply(const CGHeroInstance * hero)
{
	// The compiled catalogue resolves every installed Skill, so the roster marker
	// in the hero's captured perk rules decides; the rules were validated at capture.
	return hero && newHorizonsHeroes::requiresQuartermasterFormat(hero->getPerkState().getRules());
}

bool usesReinforcedMachines(const CGHeroInstance * hero)
{
	// Uncommanded machines use the installed creature's base health.
	if(!hero)
		return true;
	const auto & rules = hero->getPerkState().getRules();
	return rules.isStruct() && rules.Struct().contains("supportMachinePolicy")
		&& rules["supportMachinePolicy"].Integer() == 2;
}

int quartermasterRank(const CGHeroInstance * hero)
{
	const auto * catalogue = hero ? hero->getPerkState().compiledCatalogue() : nullptr;
	const auto skill = catalogue ? catalogue->skill(QUARTERMASTER_SKILL_ID) : std::nullopt;
	return skill ? std::clamp<int>(hero->getSecSkillLevel(*skill), 0, 3) : 0;
}

int supplyRating(const CGHeroInstance * hero)
{
	const auto capabilities = hero ? hero->getSiegeCapabilities() : std::nullopt;
	return capabilities ? std::max(0, capabilities->supplyRating) : 0;
}

bool hasPerk(const CGHeroInstance * hero, Perk perk)
{
	if(!hero)
		return false;
	const auto & names = QUARTERMASTER_PERK_NAMES.at(static_cast<size_t>(perk));
	if(hero->hasActivePerk(QUARTERMASTER_SKILL_ID, names.current))
		return true;
	return names.legacy && hero->hasActivePerk(QUARTERMASTER_LEGACY_SKILL_ID, names.legacy);
}

int tentInitiative(const CGHeroInstance * hero, int baseInitiative)
{
	return hasPerk(hero, Perk::SwiftOrderlies) ? baseInitiative + 3 : baseInitiative;
}

int tentSupply(const CGHeroInstance * hero)
{
	return supplyRating(hero) + (hasPerk(hero, Perk::MedicalSupplies) ? SUPPLIES_EFFECTIVE_SUPPLY : 0);
}

int cartSupply(const CGHeroInstance * hero)
{
	return supplyRating(hero) + (hasPerk(hero, Perk::OrdnanceSupplies) ? SUPPLIES_EFFECTIVE_SUPPLY : 0);
}

int64_t machinePrice(const CGHeroInstance * hero, ArtifactID machine, int64_t price)
{
	const auto * type = machine.toArtifact();
	const auto creature = type ? type->getWarMachine() : CreatureID::NONE;
	if((creature != CreatureID::AMMO_CART && creature != CreatureID::FIRST_AID_TENT)
		|| !hasPerk(hero, Perk::QuartermastersContacts))
		return price;
	return price * CONTACTS_PRICE_PERCENT / 100;
}

std::vector<std::pair<SecondarySkill, ui8>> prototypeSkillsForRoster(const CGHeroInstance & hero,
	std::vector<std::pair<SecondarySkill, ui8>> skills)
{
	if(usesSupply(&hero))
		return skills;
	// Stock hero prototypes have no Quartermaster identity to migrate.
	const auto id = LIBRARY->identifiers()->getIdentifier(
		ModScope::scopeGame(), SecondarySkill::entityType(), QUARTERMASTER_SKILL_ID, true);
	if(!id)
		return skills;
	const SecondarySkill quartermaster(*id);
	const SecondarySkill warMachines(SecondarySkill::decode(QUARTERMASTER_LEGACY_SKILL_ID));
	std::vector<std::pair<SecondarySkill, ui8>> result;
	for(auto [skill, rank] : skills)
	{
		if(skill == quartermaster)
			skill = warMachines;
		const auto existing = std::ranges::find_if(result, [skill](const auto & entry) { return entry.first == skill; });
		if(existing == result.end())
			result.emplace_back(skill, rank);
		else
			existing->second = std::max(existing->second, rank);
	}
	return result;
}

std::vector<newHorizonsHeroes::PerkSelection> prototypePerksForRoster(const CGHeroInstance & hero,
	const std::vector<newHorizonsHeroes::PerkSelection> & perks)
{
	if(usesSupply(&hero))
		return perks;
	std::vector<newHorizonsHeroes::PerkSelection> result;
	for(const auto & perk : perks)
	{
		if(perk.skillId != QUARTERMASTER_SKILL_ID)
		{
			result.push_back(perk);
			continue;
		}
		const auto names = std::ranges::find_if(QUARTERMASTER_PERK_NAMES,
			[&perk](const auto & entry) { return perk.perkId == entry.current; });
		if(names != QUARTERMASTER_PERK_NAMES.end() && names->legacy)
			result.push_back({QUARTERMASTER_LEGACY_SKILL_ID, names->legacy});
	}
	return result;
}
}
