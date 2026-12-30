/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../gui/CIntObject.h"

class CLabel;
class LRClickableAreaWText;
class TransparentFilledRectangle;
struct InfoAboutHero;

/// The plate at the foot of a hero's portrait in battle: the level and the class of the hero.
/// Hovering names both in the battle console, a click on it or on the portrait tells what the champion class gives.
class BattleHeroTitle : public CIntObject
{
	std::shared_ptr<TransparentFilledRectangle> plate;
	std::vector<std::shared_ptr<CLabel>> labels;
	std::shared_ptr<LRClickableAreaWText> area;

public:
	/// Expects the information of a hero in battle.
	explicit BattleHeroTitle(const InfoAboutHero & hero);
};
