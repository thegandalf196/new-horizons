/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CreatureElementalResistancePanel.h"

#include "../render/Colors.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/ElementalResistanceRows.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include <boost/algorithm/string/replace.hpp>

namespace
{
const ColorRGBA panelFill(0, 0, 0, 75);
const ColorRGBA panelBorder(128, 100, 75);

std::string elementText(const char * key)
{
	return LIBRARY->generaltexth->translate(std::string("new-horizons.creatureWindow.elementalResistances.") + key);
}

const char * elementKey(SpellDamageElement element)
{
	switch(element)
	{
		case SpellDamageElement::WATER: return "Water";
		case SpellDamageElement::FIRE: return "Fire";
		case SpellDamageElement::AIR: return "Air";
		default: return "Earth";
	}
}

std::string valueText(const elementalResistance::Row & row)
{
	using elementalResistance::Standing;
	switch(row.standing)
	{
		case Standing::IMMUNE: return elementText("immune");
		case Standing::PROTECTION: return "+" + std::to_string(row.percent) + "%";
		case Standing::WEAKNESS: return "-" + std::to_string(row.percent) + "%";
		default: return "0%";
	}
}

ColorRGBA valueColour(elementalResistance::Standing standing)
{
	using elementalResistance::Standing;
	switch(standing)
	{
		case Standing::IMMUNE: return Colors::YELLOW;
		case Standing::PROTECTION: return Colors::GREEN;
		case Standing::WEAKNESS: return Colors::RED;
		default: return Colors::WHITE;
	}
}

/// The row's own line under the shared explanation of the panel.
std::string rowDetail(const elementalResistance::Row & row, const std::string & name)
{
	using elementalResistance::Standing;
	const char * key = row.standing == Standing::IMMUNE ? "help.immune"
		: row.standing == Standing::PROTECTION ? "help.protection"
		: row.standing == Standing::WEAKNESS ? (row.weakSpells.empty() ? "help.weakness" : "help.spellWeakness")
		: "help.none";
	auto text = elementText(key);
	std::string spells;
	for(const auto spell : row.weakSpells)
		spells += (spells.empty() ? "" : ", ") + spell.toSpell()->getNameTranslated();
	boost::replace_all(text, "%ELEMENT%", name);
	boost::replace_all(text, "%PERCENT%", std::to_string(row.percent));
	boost::replace_all(text, "%SPELLS%", spells);
	if(row.standing == Standing::IMMUNE)
		text += " " + elementalResistance::piercedImmunityNote();
	return text;
}
}

CreatureElementalResistancePanel::CreatureElementalResistancePanel(const Point & position, const IBonusBearer & bearer)
{
	OBJECT_CONSTRUCTION;
	pos = Rect(pos.topLeft() + position, Point(WIDTH, HEIGHT));
	const auto title = elementText("title");
	const auto explanation = elementText("help");

	parts.push_back(std::make_shared<TransparentFilledRectangle>(Rect(0, 0, WIDTH, TITLE_HEIGHT), panelFill, panelBorder));
	parts.push_back(std::make_shared<CMultiLineLabel>(Rect(2, 0, WIDTH - 4, TITLE_HEIGHT), FONT_SMALL,
		ETextAlignment::CENTER, Colors::YELLOW, title));
	parts.push_back(std::make_shared<LRClickableAreaWText>(Rect(0, 0, WIDTH, TITLE_HEIGHT), title,
		"{" + title + "}\n\n" + explanation));

	const auto rows = elementalResistance::rowsFor(bearer);
	for(size_t i = 0; i < rows.size(); ++i)
	{
		const auto & row = rows[i];
		const int y = TITLE_HEIGHT - 1 + static_cast<int>(i) * ROW_HEIGHT;
		const auto key = elementKey(row.element);
		const auto name = elementText(key);
		const auto value = valueText(row);
		parts.push_back(std::make_shared<TransparentFilledRectangle>(Rect(0, y, 24, 20), panelFill, panelBorder));
		parts.push_back(std::make_shared<TransparentFilledRectangle>(Rect(23, y, WIDTH - 23, 20), panelFill, panelBorder));
		parts.push_back(std::make_shared<CPicture>(ImagePath::builtin(std::string("stackWindow/NH_iconElement") + key), 3, y + 1));
		parts.push_back(std::make_shared<CLabel>(28, y + 2, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, name));
		parts.push_back(std::make_shared<CLabel>(WIDTH - 5, y + 18, FONT_SMALL, ETextAlignment::BOTTOMRIGHT,
			valueColour(row.standing), value));
		parts.push_back(std::make_shared<LRClickableAreaWText>(Rect(0, y, WIDTH, 20), name + ": " + value,
			"{" + name + ": " + value + "}\n\n" + rowDetail(row, name) + "\n\n" + explanation));
	}
}
