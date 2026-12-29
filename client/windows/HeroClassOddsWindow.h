/*
 * HeroClassOddsWindow.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CWindowObject.h"
#include "../widgets/MiscWidgets.h"
#include "../../lib/GameConstants.h"
#include "../../lib/entities/hero/ClassSkillOdds.h"

class CGHeroInstance;
class CLabel;

/// What the window shows about one hero class.
struct HeroClassOdds
{
	std::string classTextID;
	std::string factionTextID;
	/// Weights of Attack, Defense, Spell Power and Knowledge for the point of a new level.
	std::array<int, GameConstants::PRIMARY_SKILLS> attributeChances{};
	std::array<int, GameConstants::PRIMARY_SKILLS> startingAttributes{};
	/// False for old class profiles, whose attributeChances are the points of every level.
	bool attributeIsDrawn = true;
	std::vector<newHorizonsHeroes::ClassSkillOdd> skills;

	/// The class the hero has now.
	static HeroClassOdds ofHero(const CGHeroInstance & hero);
};

/// Read-only chances of a hero class: the attribute of a new level and the Skills offered.
class HeroClassOddsWindow : public CWindowObject
{
	const CGHeroInstance & hero;
	std::vector<std::shared_ptr<CIntObject>> elements;

	/// The slots at the top; a slot without a class stays an empty frame.
	void addClassSlots(const std::vector<HeroClassOdds> & classes, size_t shown);
	/// Both return the height at which the next part starts.
	int addAttributes(const HeroClassOdds & odds, int top);
	int addSkills(const HeroClassOdds & odds, int top);
	void addText(int y, const std::string & text);

public:
	explicit HeroClassOddsWindow(const CGHeroInstance & hero);
};

/// The class line of a hero panel: a left click opens HeroClassOddsWindow.
class HeroClassNameArea : public CHoverableArea
{
	const CGHeroInstance * hero = nullptr;

public:
	HeroClassNameArea();
	/// Covers the centred label that shows the hero's class.
	void setHero(const CGHeroInstance & hero, CLabel & classLine);
	void clickPressed(const Point & cursorPosition) override;
};
