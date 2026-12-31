/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleHeroTitle.h"
#include "HeroInfoWindow.h"

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/TextAlignment.h"
#include "../render/Colors.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/texts/MetaString.h"

namespace
{
constexpr int HERO_PANEL_MIDDLE = 39;
constexpr int TITLE_TEXT_WIDTH = 68;
/// Level and class have a line each: most class names leave no room for the level beside them.
const Rect PORTRAIT_AND_TITLE(4, 6, 70, HeroInfoPanelLayout::titleTop + HeroInfoPanelLayout::titleHeight - 6);

std::string battleHeroTitleText(const char * textID, const InfoAboutHero & hero)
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
	const auto line = [this](int number, const ColorRGBA & color, const std::string & text)
	{
		labels.push_back(std::make_shared<CLabel>(HERO_PANEL_MIDDLE,
			HeroInfoPanelLayout::titleTop + number * HeroInfoPanelLayout::titleLineHeight + HeroInfoPanelLayout::titleLineHeight / 2,
			EFonts::FONT_TINY, ETextAlignment::CENTER, color, text, TITLE_TEXT_WIDTH));
	};
	line(0, Colors::WHITE, battleHeroTitleText("new-horizons.championClass.battle.level", hero));
	line(1, Colors::YELLOW, GAME->translator().translate(hero.details->classNameTextID));

	const auto title = battleHeroTitleText("new-horizons.championClass.battle.title", hero);
	auto help = "{" + title + "}";
	if(!hero.details->championPassive.empty())
		help += "\n\n" + hero.details->championPassive.toString(&GAME->translator());
	area = std::make_shared<LRClickableAreaWText>(PORTRAIT_AND_TITLE, title, help);
}
