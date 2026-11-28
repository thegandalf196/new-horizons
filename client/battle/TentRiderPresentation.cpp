/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentRiderPresentation.h"
#include "../GameEngine.h"
#include "../render/EFont.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../lib/texts/PercentageFormatting.h"
#include "../../lib/texts/TextOperations.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/CCreatureHandler.h"
#include <algorithm>

namespace tentRiderPresentation
{
using TextOperations::formatBasisPoints;
namespace
{
std::string riderPreview(const CBattleInfoCallback & battle, const battle::Unit * healer, const battle::Unit * patient)
{
	if(!newHorizonsEquipment::eligibleTentPatient(battle, healer, patient)
		|| battle.battleGetActivationOutputPercent(healer) != 100)
		return {};
	const auto * hero = battle.battleGetOwnerHero(healer);
	const auto siege = hero ? hero->getSiegeCapabilities() : std::nullopt;
	auto benefit = newHorizonsEquipment::tentRiders(*patient);
	newHorizonsEquipment::grantTentRider(benefit, newHorizonsEquipment::tentRiderGrant(
		newHorizonsEquipment::manufacture(hero, ArtifactPosition::MACH3), siege ? std::max(0, siege->siegeRating) : 0));
	const auto faction = newHorizonsEquipment::manufacture(hero, ArtifactPosition::MACH3);
	if(faction == FactionID::RAMPART)
		return "Grove " + std::to_string(benefit.grovePendingHP) + " HP next turn";
	if(faction == FactionID::TOWER)
		return "Ward " + std::to_string(benefit.wardRemainingHP) + " HP";
	if(faction == FactionID::INFERNO)
		return "Fire return " + formatBasisPoints(benefit.painReturnBasisPoints);
	if(faction == FactionID::DUNGEON)
		return "Pierce " + formatBasisPoints(benefit.apothecaryBasisPoints);
	if(faction == FactionID::STRONGHOLD)
		return "Damage +" + formatBasisPoints(benefit.yurtBasisPoints);
	if(faction == FactionID::FORTRESS)
		return "Poison clear; PDR " + formatBasisPoints(benefit.hutReductionBasisPoints);
	if(faction == FactionID::CONFLUX)
		return "MR +" + formatBasisPoints(benefit.sanctuaryBasisPoints);
	return {};
}

std::string treatmentLine(const CBattleInfoCallback & battle, const battle::Unit * healer,
	const battle::Unit & patient, int percent, const std::string & prefix, int lineWidth)
{
	const auto treatment = battle.battleGetFirstAidHealingPreview(healer, &patient, percent);
	std::string details = ": heal " + std::to_string(treatment.survivorHealedHP) + " HP; "
		+ std::to_string(treatment.restoredCount) + " restored (" + std::to_string(treatment.restoredHP) + " HP)";
	const auto rider = riderPreview(battle, healer, &patient);
	if(!rider.empty()) details += " | " + rider;
	else if(treatment.intrinsicCleanse) details += " | cleanse";
	const auto font = ENGINE->renderHandler().loadFont(FONT_SMALL);
	const auto fits = [&](const std::string & name)
	{
		return font->getStringWidth(prefix + name + details) <= static_cast<size_t>(std::max(1, lineWidth));
	};
	std::string name = patient.unitType()->getNamePluralTranslated();
	if(fits(name)) return prefix + name + details;
	// Keep both recovery ledgers and the rider. Elided localized names retain
	// their exact stack ID, matching the existing targeted-Order help notation.
	const std::string identity = " #" + std::to_string(patient.unitId());
	const auto characters = TextOperations::getUnicodeCharactersCount(name);
	if(characters > 64)
		TextOperations::trimRightUnicode(name, characters - 64);
	while(!name.empty() && !fits(name + "..." + identity))
		TextOperations::trimRightUnicode(name);
	return prefix + (name.empty() ? "Stack" + identity : name + "..." + identity) + details;
}
}

std::string preview(const CBattleInfoCallback & battle, const battle::Unit * healer,
	const battle::Unit * patient, int lineWidth)
{
	if(!newHorizonsEquipment::eligibleTentPatient(battle, healer, patient))
		return {};
	const bool normal = battle.battleGetActivationOutputPercent(healer) == 100;
	auto result = treatmentLine(battle, healer, *patient, 100, normal ? "" : "Quartermaster 50% ", lineWidth);
	if(const auto * secondary = battle.battleGetFirstAidTriageTarget(healer, patient))
	{
		result += "\n" + treatmentLine(battle, healer, *secondary, 50, "Triage ", lineWidth);
	}
	return result;
}
}
