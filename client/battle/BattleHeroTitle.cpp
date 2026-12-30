/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleHeroTitle.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/TextAlignment.h"
#include "../render/Colors.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/texts/MetaString.h"

namespace
{
/// Inside the frame of the hero panel, wider than the portrait: the longest class names need it.
const Rect TITLE_PLATE(4, 47, 70, 23);
const Rect PORTRAIT_AND_PLATE(4, 6, 70, 64);
const ColorRGBA TITLE_PLATE_FILL(0, 0, 0, 170);
const ColorRGBA TITLE_PLATE_FRAME(123, 97, 57);

std::string levelText(const char * textID, const InfoAboutHero & hero)
{
	MetaString text;
	text.appendTextID(textID);
	text.replaceTokenNumber("%LEVEL%", hero.details->level);
	text.replaceTokenTextID("%CLASS%", hero.details->classNameTextID);
	return text.toString(&GAME->translator());
}
}

BattleHeroTitle::BattleHeroTitle(const InfoAboutHero & hero)
	: CIntObject(0)
{
	OBJECT_CONSTRUCTION;
	plate = std::make_shared<TransparentFilledRectangle>(TITLE_PLATE, TITLE_PLATE_FILL, TITLE_PLATE_FRAME);
	const int middle = TITLE_PLATE.x + TITLE_PLATE.w / 2;
	labels.push_back(std::make_shared<CLabel>(middle, TITLE_PLATE.y + 6, EFonts::FONT_TINY, ETextAlignment::CENTER, Colors::WHITE,
		levelText("new-horizons.championClass.battle.level", hero), TITLE_PLATE.w - 4));
	labels.push_back(std::make_shared<CLabel>(middle, TITLE_PLATE.y + 16, EFonts::FONT_TINY, ETextAlignment::CENTER, Colors::YELLOW,
		GAME->translator().translate(hero.details->classNameTextID), TITLE_PLATE.w - 4));

	const auto title = levelText("new-horizons.championClass.battle.title", hero);
	auto help = "{" + title + "}";
	if(!hero.details->championPassive.empty())
		help += "\n\n" + hero.details->championPassive.toString(&GAME->translator());
	area = std::make_shared<LRClickableAreaWText>(PORTRAIT_AND_PLATE, title, help);
}
