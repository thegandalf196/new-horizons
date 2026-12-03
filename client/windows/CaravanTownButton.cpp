/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CaravanTownButton.h"
#include "CaravanWindow.h"

#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/WindowHandler.h"
#include "../gui/Shortcut.h"
#include "../widgets/CGarrisonInt.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../widgets/Buttons.h"
#include "render/Canvas.h"
#include "render/Colors.h"

#include <array>
#include <string_view>

namespace
{
// Native-size original pixel glyph. The button supplies the shared leather
// surface and bevel, as well as the one-pixel pressed offset.
constexpr std::array<std::string_view, 19> wagon = {
	"       +++++                          ",
	"    +++++++++++                       ",
	"   +++++#+++++++             +   +    ",
	"  +++++#+++++#+#             +++++    ",
	"  +++##+++++#+##            ++++++++  ",
	"  +++#+++++#+###           ++++ ++++ ",
	"  ++#++++++#+###          +++++   +++",
	"  ++#+++++#+####         +++++#    +#",
	"  ++++++++++++++  ++++++++++++#      ",
	"  ############## ##+++++++++##       ",
	"  +++++++++++++++++++++++++##        ",
	"   ###########   #++++++++##         ",
	"      +++++      #++#  #++#          ",
	"     ++ + ++      ++    ++           ",
	"    ++  +  ++      ++   ++           ",
	"    ++++++++        ++   ++          ",
	"     ++ + ++         ++   ++         ",
	"      +++++          ++    ++        ",
	"                                      ",
};

class CaravanGlyph final : public CIntObject
{
public:
	CaravanGlyph()
	{
		pos.w = static_cast<int>(wagon.front().size());
		pos.h = static_cast<int>(wagon.size());
	}

	void showAll(Canvas & to) override
	{
		for(size_t y = 0; y < wagon.size(); ++y)
			for(size_t x = 0; x < wagon[y].size(); ++x)
			{
				const char pixel = wagon[y][x];
				if(pixel != ' ')
					to.drawColor(Rect(pos.x + static_cast<int>(x), pos.y + static_cast<int>(y), 1, 1),
						pixel == '+' ? Colors::YELLOW : Colors::METALLIC_GOLD);
			}
	}
};
}

std::shared_ptr<CGarrisonInt> makeTownGarrison(const CGTownInstance * town)
{
	auto garrison = std::make_shared<CGarrisonInt>(Point(305, 387), 4, Point(0, 96),
		town->getUpperArmy(), town->getVisitingHero());
	garrison->setRedrawParent(true);
	return garrison;
}

std::shared_ptr<CButton> makeTownGarrisonActionButton(Point position, ObjectInstanceID town,
	const std::shared_ptr<CGarrisonInt> & garrison)
{
	if(!GAME->interface()->cb->caravansEnabled())
	{
		auto split = std::make_shared<CButton>(position, AnimationPath::builtin("TSBTNS"),
			CButton::tooltip(LIBRARY->generaltexth->translate("core.tcommand.3")),
			[weakGarrison = std::weak_ptr<CGarrisonInt>(garrison)]()
			{
				if(const auto current = weakGarrison.lock())
					current->splitClick();
			}, EShortcut::HERO_ARMY_SPLIT);
		garrison->addSplitBtn(split);
		return split;
	}
	auto result = std::make_shared<CButton>(position, AnimationPath::builtin("settingsWindow/button46"),
		CButton::tooltip("Caravans", "Recruit from owned dwellings, transfer town garrisons, and manage caravans in transit."),
		[town]() { ENGINE->windows().createAndPushWindow<CaravanWindow>(town); });
	{
		OBJECT_CONSTRUCTION_TARGETED(result.get());
		result->setOverlay(std::make_shared<CaravanGlyph>());
	}
	result->block(!GAME->interface()->playerID.isValidPlayer());
	return result;
}
