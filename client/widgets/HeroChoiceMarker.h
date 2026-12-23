/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../gui/CIntObject.h"

class CGHeroInstance;
class CLabel;
class CPicture;

/// A golden arrow with the number of choices a hero has still to make, in the lower right corner
/// of its portrait. A click on the arrow or its number opens the oldest one; the rest of the
/// portrait keeps its own click. Hidden when there is none and on other players' heroes.
class HeroChoiceMarker : public CIntObject
{
	const CGHeroInstance * hero = nullptr;
	CIntObject & hoverArea; ///< writes the portrait's own status bar text
	std::string shownHelp;
	std::shared_ptr<CPicture> arrow;
	std::vector<std::shared_ptr<CLabel>> number; ///< a dark outline, then the number itself

	Rect clickArea() const;
	bool receiveEvent(const Point & position, int eventType) const override;

public:
	enum class Click
	{
		OPENS_CHOICE,
		LEFT_TO_PARENT ///< the parent asks isOnArrow() in its own click
	};

	/// `portrait` is relative to the parent. `hoverArea` must live as long as the marker.
	HeroChoiceMarker(const CGHeroInstance * hero, const Rect & portrait, CIntObject & hoverArea, Click click = Click::OPENS_CHOICE);

	void setHero(const CGHeroInstance * newHero);
	void update();

	/// True if the marker shows and the position is on its arrow or number.
	bool isOnArrow(const Point & position) const;

	/// Appends the number of choices to a portrait's status bar text.
	static std::string describe(const std::string & portraitText, const CGHeroInstance & hero);

	void clickPressed(const Point & cursorPosition) override;
	void showPopupWindow(const Point & cursorPosition) override;
	void mouseMoved(const Point & cursorPosition, const Point & lastUpdateDistance) override;
	void hover(bool on) override;
};
