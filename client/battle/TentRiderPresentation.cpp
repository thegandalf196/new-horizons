/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentRiderPresentation.h"
#include "../GameEngine.h"
#include "../render/EFont.h"
#include "../render/IFont.h"
#include "../render/IRenderHandler.h"
#include "../../lib/battle/tentActions/TentActionPlan.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/CBattleInfoCallback.h"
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

std::string buffPreview(const tentActions::Plan & plan)
{
	if(plan.buffs.empty())
		return {};
	std::string names;
	for(const auto spell : plan.buffs)
	{
		if(!names.empty())
			names += text("buffSeparator");
		names += spell.toSpell()->getNameTranslated();
	}
	return text("rider", {{"%value%", text("buff", {{"%spells%", names}})}});
}

/// The row pattern of one Tent action, with %patient% still to fill.
std::string actionPattern(const CBattleInfoCallback & battle, const battle::Unit * healer,
	const battle::Unit & patient, const std::string & prefix)
{
	const auto context = tentActions::context(battle, healer);
	const auto plan = context ? std::optional(tentActions::plan(*context, patient)) : std::nullopt;
	if(plan && plan->kind == tentActions::Kind::ARCANE_WARD)
		return text("cleanseRow", {{"%role%", prefix},
			{"%spell%", plan->cleansedSpell.hasValue() ? plan->cleansedSpell.toSpell()->getNameTranslated() : "-"},
			{"%mana%", std::to_string(plan->mana)}});
	if(plan && plan->kind == tentActions::Kind::SHAMAN_TONIC)
		return text("tonicRow", {{"%role%", prefix},
			{"%share%", formatBasisPoints(plan->tonic.tonicBasisPoints)},
			{"%cap%", std::to_string(plan->tonic.tonicCapHP)}});
	const auto treatment = battle.battleGetFirstAidHealingPreview(healer, &patient, 100);
	return text("row", {{"%role%", prefix},
		{"%wounds%", std::to_string(treatment.survivorHealedHP)},
		{"%count%", std::to_string(treatment.restoredCount)},
		{"%restoredHP%", std::to_string(treatment.restoredHP)},
		{"%rider%", plan ? buffPreview(*plan) : std::string()}});
}

std::string treatmentLine(const CBattleInfoCallback & battle, const battle::Unit * healer,
	const battle::Unit & patient, const std::string & prefix, int lineWidth)
{
	const auto pattern = actionPattern(battle, healer, patient, prefix);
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
	// Keep the action's values. Elided localized names retain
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
	return treatmentLine(battle, healer, *patient, normal ? "" : text("quartermaster"), lineWidth);
}
}
