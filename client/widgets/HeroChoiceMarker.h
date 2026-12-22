/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../gui/CIntObject.h"

class CGHeroInstance;
class CLabel;
class CPicture;

/// The number of choices a hero has still to make, in the lower right corner of its portrait.
/// A click opens the oldest one. Hidden when there is none, and on other players' heroes.
class HeroChoiceMarker : public CIntObject
{
	const CGHeroInstance * hero = nullptr;
	std::shared_ptr<CPicture> box;
	std::shared_ptr<CLabel> number;

public:
	/// `portrait` is relative to the parent.
	HeroChoiceMarker(const CGHeroInstance * hero, const Rect & portrait);

	void setHero(const CGHeroInstance * newHero);
	void update();

	/// Appends the number of choices to a portrait's status bar text.
	static std::string describe(const std::string & portraitText, const CGHeroInstance & hero);

	void clickPressed(const Point & cursorPosition) override;
};
