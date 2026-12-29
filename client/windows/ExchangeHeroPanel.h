/*
 * ExchangeHeroPanel.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once

#include "../gui/CIntObject.h"

class CAnimImage;
class CGHeroInstance;
class CHeroArea;
class CLabel;
class CSecSkillPlace;
class HeroClassLeanIndicator;
class HeroExperienceBar;
class LRClickableAreaWText;
class LRClickableAreaWTextComp;
class MoraleLuckBox;

/// One hero's readouts in the New Horizons exchange window: the hero window's
/// header, specialty, experience, stat row, capability cells and Skills with
/// their perk slots, laid out by exchangeLayout. Equipment, army and buttons
/// belong to the window, which owns artifact and garrison interaction.
class ExchangeHeroPanel : public CIntObject
{
	struct StatCell
	{
		std::shared_ptr<CIntObject> icon;
		std::shared_ptr<CLabel> label;
		std::shared_ptr<CLabel> value;
		std::shared_ptr<CLabel> growth;
		std::shared_ptr<LRClickableAreaWText> area;
	};
	struct SkillRow
	{
		std::shared_ptr<CSecSkillPlace> skill;
		std::shared_ptr<CLabel> rank;
		std::shared_ptr<CLabel> name;
		std::array<std::shared_ptr<CAnimImage>, 3> perkIcons;
		std::array<std::shared_ptr<CIntObject>, 3> lentPerkFrames;
		std::array<std::shared_ptr<LRClickableAreaWText>, 3> perkAreas;
	};

	const CGHeroInstance * hero;
	int side;
	bool leadership;

	std::shared_ptr<CHeroArea> portrait;
	std::shared_ptr<CLabel> name;
	std::shared_ptr<CLabel> title;
	std::shared_ptr<HeroClassLeanIndicator> classLean;
	std::array<std::shared_ptr<LRClickableAreaWTextComp>, 4> primaryAreas;
	std::array<std::shared_ptr<CLabel>, 4> primaryValues;
	std::array<std::shared_ptr<CLabel>, 4> primaryGrowth;
	std::shared_ptr<CAnimImage> specialtyImage;
	std::shared_ptr<CLabel> specialtyName;
	std::shared_ptr<LRClickableAreaWText> specialtyArea;
	std::shared_ptr<CLabel> experienceValue;
	std::shared_ptr<HeroExperienceBar> experienceBar;
	std::shared_ptr<LRClickableAreaWText> experienceArea;
	std::shared_ptr<MoraleLuckBox> morale;
	std::shared_ptr<MoraleLuckBox> luck;
	StatCell siege;
	StatCell supply;
	std::array<StatCell, 5> statRow; // heroStatRow::Cell order
	std::array<SkillRow, 8> skills;
	std::vector<std::shared_ptr<CIntObject>> decorations;

	/// Left edge of a block placed at `x` (left-hero panel coordinates) with width `w`.
	int blockX(int x, int w) const;
	void createHeader();
	void createSecondLine();
	void createStatRow();
	void createSkills();
	void refreshStatRow();
	void refreshSkills();
	void centerValueAndGrowth(StatCell & cell, int center, int y);

public:
	/// `side` 0 is the left hero; the right hero's blocks mirror its positions.
	ExchangeHeroPanel(const CGHeroInstance * hero, int side, bool leadership);

	/// Reread every value from the hero, after any transfer or level change.
	void refresh();
	/// Opens the hero window, unless an artifact is held by the cursor.
	void setPortraitCallback(std::function<void()> callback);
};
