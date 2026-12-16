/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ElementalResistanceRows.h"

#include "CSpellHandler.h"
#include "IncomingMagicalDamage.h"
#include "../GameLibrary.h"
#include "../battle/resistance/ResistanceTypes.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/IBonusBearer.h"
#include "../texts/CGeneralTextHandler.h"
#include "../texts/PercentageFormatting.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace elementalResistance
{
namespace
{
/// The largest damage weakness against spells of the element, when it covers
/// more than half of them; the spells it covers.
std::pair<int32_t, std::vector<SpellID>> spellWeakness(const IBonusBearer & bearer, SpellDamageElement element)
{
	size_t tagged = 0;
	int32_t largest = 0;
	std::vector<SpellID> weak;
	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell || spell->getDamageElement() != element)
			continue;
		++tagged;
		const auto value = bearer.valOfBonuses(BonusType::MORE_DAMAGE_FROM_SPELL, BonusSubtypeID(spell->getId()));
		if(value <= 0)
			continue;
		largest = std::max(largest, value);
		weak.push_back(spell->getId());
	}
	if(weak.size() * 2 <= tagged)
		return {0, {}};
	return {largest, std::move(weak)};
}
}

std::array<Row, 4> rowsFor(const IBonusBearer & bearer)
{
	std::array<Row, 4> rows;
	for(size_t i = 0; i < PANEL_ORDER.size(); ++i)
	{
		auto & row = rows[i];
		row.element = PANEL_ORDER[i];
		const auto total = spells::incomingElementPercent(bearer, row.element);
		if(total <= -100)
		{
			row.standing = Standing::IMMUNE;
			continue;
		}
		auto [spellPercent, weakSpells] = spellWeakness(bearer, row.element);
		if(total > 0 || spellPercent > 0)
		{
			row.standing = Standing::WEAKNESS;
			row.percent = static_cast<int32_t>(std::max<int64_t>(total, 0)) + spellPercent;
			row.weakSpells = std::move(weakSpells);
		}
		else if(total < 0)
		{
			row.standing = Standing::PROTECTION;
			row.percent = static_cast<int32_t>(std::min<int64_t>(-total, resistance::EFFECTIVE_CAP_BASIS_POINTS / 100));
		}
	}
	return rows;
}

bool pierceableImmunity(const Bonus & bonus)
{
	return bonus.type == BonusType::LEVEL_SPELL_IMMUNITY || bonus.type == BonusType::SPELL_GROUNDING
		|| (bonus.type == BonusType::ELEMENTAL_SPELL_DAMAGE_RECEIVED && bonus.val <= -100);
}

std::string piercedImmunityNote()
{
	auto text = LIBRARY->generaltexth->translate("new-horizons.creature.piercedImmunity");
	boost::replace_all(text, "%VALUE%", TextOperations::formatBasisPoints(resistance::EFFECTIVE_CAP_BASIS_POINTS));
	return text;
}
}

VCMI_LIB_NAMESPACE_END
