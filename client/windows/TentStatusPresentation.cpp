/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentStatusPresentation.h"
#include "../widgets/SupportEquipmentPresentation.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/battle/tentActions/TentActionPlan.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/texts/PercentageFormatting.h"

namespace tentStatusPresentation
{
namespace
{
using TextOperations::formatBasisPoints;

std::string actionValue(const tentActions::Context & context)
{
	using namespace tentActions;
	const auto percent = scalePercent(100 + newHorizonsEquipment::tentDirectTreatmentPercent(
		context.hero, context.faction, false), context.outputPercent);
	const auto hp = [&](int64_t base) { return std::to_string(scalePercent(base, percent)); };
	switch(context.kind)
	{
	case Kind::HOSPITALLER:
		return "Treats " + hp(hospitallerTreatment(context.supply)) + " HP";
	case Kind::ARCANE_WARD:
		return "Cleanse 1 · +" + std::to_string(scalePercent(arcaneWardMana(context.supply), context.outputPercent)) + " Mana";
	case Kind::WITCH_HUT:
		return "Treats " + hp(witchHutTreatment(context.supply)) + " HP · buff "
			+ std::to_string(scalePercent(witchHutSpellPower(context.supply), context.outputPercent)) + " SP";
	case Kind::SHAMAN_TONIC:
		return "Tonic " + formatBasisPoints(scalePercent(yurtTonicBasisPoints(context.supply), percent))
			+ " · up to " + hp(yurtTonicCap(context.supply)) + " HP";
	default:
		break;
	}
	const auto pool = newHorizonsEquipment::typedTentOutput(context.hero, context.outputPercent, true,
		nullptr, context.battle);
	return "Treats " + std::to_string(pool.value_or(0)) + " HP";
}

std::string tonicText(const battle::TentRiderState & tonic)
{
	return "Tonic " + formatBasisPoints(tonic.tonicBasisPoints) + " · up to " + std::to_string(tonic.tonicCapHP) + " HP";
}
}

std::vector<Row> rows(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	std::vector<Row> result;
	if(const auto context = tentActions::context(battle, &unit))
	{
		if(const auto * variant = newHorizonsEquipment::deployedMachineVariant(context->hero, unit))
			result.push_back({actionValue(*context), variant->getCreatureIconSmall(),
				"{" + variant->getNameTranslated() + "}\n\n"
					+ supportEquipmentPresentation::description(*variant, context->hero)});
	}
	const auto & tonic = newHorizonsEquipment::tentRiders(unit);
	if(!tonic.empty())
		result.push_back({tonicText(tonic) + (tonic.tonicArmed ? " (this turn)" : ""), {},
			"{Shaman's Yurt tonic}\n\nThis stack's first melee attack on its next turn restores "
				+ formatBasisPoints(tonic.tonicBasisPoints) + " of the HP it removes, up to "
				+ std::to_string(tonic.tonicCapHP)
				+ " HP: surviving wounds first, then fallen creatures. The tonic is used up after that turn."});
	return result;
}
}
