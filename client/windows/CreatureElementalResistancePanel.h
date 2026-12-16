/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../gui/CIntObject.h"

VCMI_LIB_NAMESPACE_BEGIN
class IBonusBearer;
VCMI_LIB_NAMESPACE_END

/// The creature window's "Elemental Resistances" panel: a titled frame and
/// one row per element (Water, Fire, Air, Earth) with its icon, its name and
/// the protection, weakness or immunity the creature holds against it.
class CreatureElementalResistancePanel : public CIntObject
{
	std::vector<std::shared_ptr<CIntObject>> parts;

public:
	static constexpr int WIDTH = 113;
	/// Two lines of FONT_SMALL: the title wraps at this width.
	static constexpr int TITLE_HEIGHT = 34;
	static constexpr int ROW_HEIGHT = 19;
	static constexpr int HEIGHT = TITLE_HEIGHT + 4 * ROW_HEIGHT + 1;

	CreatureElementalResistancePanel(const Point & position, const IBonusBearer & bearer);
};
