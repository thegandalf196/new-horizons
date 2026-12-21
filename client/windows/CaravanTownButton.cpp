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
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../widgets/Buttons.h"
#include "render/Canvas.h"
#include "render/Colors.h"

#include <array>
#include <string_view>

namespace
{
// Native-size 3-tone gilded pixel glyph: covered 2-wheel merchant wagon hitched
// to a slender, long-legged trotting horse on a unified ground line.
constexpr std::array<std::string_view, 20> wagon = {
	"                                    H H   ",
	"                                   HHGH   ",
	"                                  HHGGGH  ",
	"                                 HHGGDGGH ",
	"    HHHHHH                      HHGGGGGGGH",
	"  HHGGGGGGHH                   HHGGGBB GBB",
	" HGGGBGGGBGGH                 HHGGGGGB    ",
	"HGGGBGGGGGBGGH               HHGGGGGB     ",
	"HGGBGGGGGGGBGGH       HHHHH  HGGGGGB      ",
	"HGGGBGGGGGBGGGH     HHGGGGGHHLGGGGGGB     ",
	"HGGGBGGGGGBGGGH    HGGGGGGBGHLGGGGGGGB    ",
	"HHHHHHHHHHHHHHH   HGGBGGGGLLLLGGGGGGGB    ",
	"GGGGGGGGGGGGGGG  HGBBGLLLLLLHHBGGGGGB     ",
	"BBBBBBBBBBBBBBBHHHHBG  HGGGB   BGG BGB    ",
	" BBBBBBBBBBBBBB  HGB   HGGBGB  HGB  BGH   ",
	"  HHH     HHH   HGB   HGB  GB  HGB   BGH  ",
	" HDHDH   HDHDH  HGB   HGB  GB  HGB    BGH ",
	" HHHHH   HHHHH  GB   HGB   GB  HGB     BGH",
	" HDHDH   HDHDH       HGB   GB  HGB     BGH",
	"  BBB     BBB        LLB   LLB LLB     LLB",
};

ColorRGBA caravanPixel(char pixel)
{
	switch(pixel)
	{
	case 'H': return ColorRGBA(254, 243, 159, 255);
	case 'G': return ColorRGBA(228, 192,  98, 255);
	case 'B': return ColorRGBA(156, 114,  42, 255);
	case 'L': return ColorRGBA( 84,  50,  22, 255);
	default:  return ColorRGBA( 28,  16,   8, 255);
	}
}

class CaravanGlyph final : public CIntObject
{
public:
	CaravanGlyph()
	{
		pos.w = static_cast<int>(wagon.front().size()) + 1;
		pos.h = static_cast<int>(wagon.size()) + 1;
	}

	void showAll(Canvas & to) override
	{
		const ColorRGBA shadow(18, 10, 4, 210);
		for(size_t y = 0; y < wagon.size(); ++y)
			for(size_t x = 0; x < wagon[y].size(); ++x)
				if(wagon[y][x] != ' ')
					to.drawColor(Rect(pos.x + static_cast<int>(x) + 1, pos.y + static_cast<int>(y) + 1, 1, 1), shadow);
		for(size_t y = 0; y < wagon.size(); ++y)
			for(size_t x = 0; x < wagon[y].size(); ++x)
				if(wagon[y][x] != ' ')
					to.drawColor(Rect(pos.x + static_cast<int>(x), pos.y + static_cast<int>(y), 1, 1), caravanPixel(wagon[y][x]));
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
	auto result = std::make_shared<CButton>(position, AnimationPath::builtin("townRightButton48"),
		CButton::tooltip("Caravans", "Recruit from owned dwellings, transfer town garrisons, and manage caravans in transit."),
		[town]() { ENGINE->windows().createAndPushWindow<CaravanWindow>(town); });
	{
		OBJECT_CONSTRUCTION_TARGETED(result.get());
		result->setOverlay(std::make_shared<CaravanGlyph>());
	}
	result->block(!GAME->interface()->playerID.isValidPlayer());
	return result;
}
