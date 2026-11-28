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
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include <boost/algorithm/string/replace.hpp>
#include <algorithm>
#include <initializer_list>
#include <utility>

namespace tentRiderPresentation
{
using TextOperations::formatBasisPoints;
namespace
{
std::string text(const std::string & key,
	std::initializer_list<std::pair<std::string, std::string>> values = {})
{
	// The registered English base remains the translator's fallback for locales
	// without these entries. Substitute named tokens before measuring the row.
	auto result = LIBRARY->generaltexth->translate("new-horizons.combat.firstAid.preview." + key);
	for(const auto & [token, value] : values)
		boost::algorithm::replace_all(result, token, value);
	return result;
}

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
		return text("grove", {{"%value%", std::to_string(benefit.grovePendingHP)}});
	if(faction == FactionID::TOWER)
		return text("ward", {{"%value%", std::to_string(benefit.wardRemainingHP)}});
	if(faction == FactionID::INFERNO)
		return text("pain", {{"%value%", formatBasisPoints(benefit.painReturnBasisPoints)}});
	if(faction == FactionID::DUNGEON)
		return text("apothecary", {{"%value%", formatBasisPoints(benefit.apothecaryBasisPoints)}});
	if(faction == FactionID::STRONGHOLD)
		return text("yurt", {{"%value%", formatBasisPoints(benefit.yurtBasisPoints)}});
	if(faction == FactionID::FORTRESS)
		return text("hut", {{"%value%", formatBasisPoints(benefit.hutReductionBasisPoints)}});
	if(faction == FactionID::CONFLUX)
		return text("sanctuary", {{"%value%", formatBasisPoints(benefit.sanctuaryBasisPoints)}});
	return {};
}

std::string treatmentLine(const CBattleInfoCallback & battle, const battle::Unit * healer,
	const battle::Unit & patient, int percent, const std::string & prefix, int lineWidth)
{
	const auto treatment = battle.battleGetFirstAidHealingPreview(healer, &patient, percent);
	auto rider = riderPreview(battle, healer, &patient);
	if(rider.empty() && treatment.intrinsicCleanse) rider = text("cleanse");
	const auto pattern = text("row", {{"%role%", prefix},
		{"%wounds%", std::to_string(treatment.survivorHealedHP)},
		{"%count%", std::to_string(treatment.restoredCount)},
		{"%restoredHP%", std::to_string(treatment.restoredHP)},
		{"%rider%", rider.empty() ? "" : text("rider", {{"%value%", rider}})}});
	const auto line = [&](const std::string & name)
	{
		auto result = pattern;
		boost::algorithm::replace_all(result, "%patient%", name);
		return result;
	};
	const auto font = ENGINE->renderHandler().loadFont(FONT_SMALL);
	const auto fits = [&](const std::string & name)
	{
		return font->getStringWidth(line(name)) <= static_cast<size_t>(std::max(1, lineWidth));
	};
	std::string name = patient.unitType()->getNamePluralTranslated();
	if(fits(name)) return line(name);
	// Keep both recovery ledgers and the rider. Elided localized names retain
	// their exact stack ID, matching the existing targeted-Order help notation.
	const auto shortened = [&](const std::string & name)
	{
		return text(name.empty() ? "stack" : "shortName",
			{{"%name%", name}, {"%id%", std::to_string(patient.unitId())}});
	};
	const auto characters = TextOperations::getUnicodeCharactersCount(name);
	if(characters > 64)
		TextOperations::trimRightUnicode(name, characters - 64);
	while(!name.empty() && !fits(shortened(name)))
		TextOperations::trimRightUnicode(name);
	return line(shortened(name));
}
}

std::string preview(const CBattleInfoCallback & battle, const battle::Unit * healer,
	const battle::Unit * patient, int lineWidth)
{
	if(!newHorizonsEquipment::eligibleTentPatient(battle, healer, patient))
		return {};
	const bool normal = battle.battleGetActivationOutputPercent(healer) == 100;
	auto result = treatmentLine(battle, healer, *patient, 100, normal ? "" : text("quartermaster"), lineWidth);
	if(const auto * secondary = battle.battleGetFirstAidTriageTarget(healer, patient))
	{
		result += "\n" + treatmentLine(battle, healer, *secondary, 50, text("triage"), lineWidth);
	}
	return result;
}
}
