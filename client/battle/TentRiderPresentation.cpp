/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentRiderPresentation.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include "../../lib/texts/PercentageFormatting.h"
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
		return " | Delayed survivor healing up to " + std::to_string(benefit.grovePendingHP) + " HP on the next normal turn";
	if(faction == FactionID::TOWER)
		return " | Ward absorbs " + std::to_string(benefit.wardRemainingHP) + " hostile spell damage until the next normal turn";
	if(faction == FactionID::INFERNO)
		return " | The next primary melee hit returns " + formatBasisPoints(benefit.painReturnBasisPoints) + " actual HP lost as Fire damage";
	if(faction == FactionID::DUNGEON)
		return " | The next chosen physical strike pierces " + formatBasisPoints(benefit.apothecaryBasisPoints) + " Creature Defense";
	if(faction == FactionID::STRONGHOLD)
		return " | The next normal turn's first attack gains " + formatBasisPoints(benefit.yurtBasisPoints) + " direct damage";
	if(faction == FactionID::FORTRESS)
		return " | Clears Poison and grants " + formatBasisPoints(benefit.hutReductionBasisPoints) + " physical damage reduction until the next normal turn";
	if(faction == FactionID::CONFLUX)
		return " | Grants " + formatBasisPoints(benefit.sanctuaryBasisPoints) + " Magic Resistance until the next normal turn";
	return {};
}
}

std::string preview(const CBattleInfoCallback & battle, const battle::Unit * healer, const battle::Unit * patient)
{
	if(!newHorizonsEquipment::eligibleTentPatient(battle, healer, patient))
		return {};
	const bool normal = battle.battleGetActivationOutputPercent(healer) == 100;
	auto result = normal ? riderPreview(battle, healer, patient)
		: " | Quartermaster: 50% raw treatment; no cleansing or timed benefit";
	if(const auto * secondary = battle.battleGetFirstAidTriageTarget(healer, patient))
	{
		const auto treatment = battle.battleGetFirstAidHealingPreview(healer, secondary, 50);
		result += " | Triage: " + secondary->unitType()->getNamePluralTranslated()
			+ " recover " + std::to_string(treatment.totalHealedHP()) + " HP and "
			+ std::to_string(treatment.restoredCount) + " creatures (50% treatment)";
	}
	return result;
}
}
