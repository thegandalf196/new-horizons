/*
 * HeroInfoWindow.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../windows/CWindowObject.h"

#include "BattleSidePanel.h"

class BattleHeroTitle;
class CLabel;
class CAnimImage;
class CPicture;
class TransparentFilledRectangle;
class LRClickableAreaWText;
class CFilledTexture;

struct InfoAboutHero;

namespace HeroInfoPanelLayout
{
/// The lines with the level and the class, between the portrait and the attributes.
constexpr int titleTop = 76;
constexpr int titleLineHeight = 11;
constexpr int titleHeight = 2 * titleLineHeight;
constexpr int height = 200 + titleHeight;
constexpr int width = 77;
constexpr int backgroundInset = 1;
constexpr int compactPanelOffsetY = 195;
constexpr int luckIconY = 143 + titleHeight;
constexpr int luckIconHeight = 22;
constexpr int effectAreaLeft = 4;
constexpr int effectAreaTop = 204 + titleHeight;
constexpr int effectAreaWidth = 70;
constexpr int effectAreaRowHeight = 32;
constexpr int heroActionStateLineHeight = 14;
constexpr int heroActionStateHeaderHeight = 18;
constexpr int heroActionStatePanelPadding = 6;
constexpr int heroActionStatePanelHeight = heroActionStateHeaderHeight
	+ heroActionStateLineHeight + heroActionStatePanelPadding;
constexpr int effectAreaIconSize = 16;
constexpr int spellPointsLabelY = 174 + titleHeight;
constexpr int spellPointsValueY = 186 + titleHeight;
}

/// Render-ready, read-only status contributed by a battle skill or active battle state.
struct CombatStatusEntry
{
	/// Optional builtin image key. Empty entries retain the text-only layout.
	std::string icon;
	std::string label;
	std::string value;
	/// Full popup contents, including the untrimmed label and current value.
	std::string tooltip;

	bool operator==(const CombatStatusEntry &) const = default;
};

/// The stance in force; everything is empty when there is none.
struct HeroStanceStatus
{
	std::string label;
	std::string value; ///< a name short enough for one line of the panel
	std::string statusbar;
	std::string tooltip;

	bool operator==(const HeroStanceStatus &) const = default;
};

/// Compact read-only indicators assembled from generic combat-status entries.
class HeroBattleStatusArea : public CIntObject
{
	std::vector<std::shared_ptr<CFilledTexture>> textures;
	std::vector<std::shared_ptr<TransparentFilledRectangle>> backgrounds;
	std::vector<std::shared_ptr<CPicture>> statusIcons;
	std::vector<std::shared_ptr<CLabel>> labels;
	std::vector<CombatStatusEntry> statusEntries;
	bool hasVisibleStatus = false;
	bool normalHeroActionAvailable = false;
	bool showNormalHeroAction = false;
	HeroStanceStatus stance;
	std::string statusbarText;
	std::string helpText;
	bool renderDuringShow = true;

	void refreshContents();
	void addCommandPanel(int top);
	std::string heroActionState() const;
	void addHelp(const std::string & statusbar, const std::string & help);
	void addFramedBackground(const Rect & bounds);

public:
	HeroBattleStatusArea(const Point & position);
	void setStatus(const std::vector<CombatStatusEntry> & entries,
		bool normalHeroActionAvailable, bool showNormalHeroAction, const HeroStanceStatus & stance);
	int statusHeight() const;
	void setRenderDuringShow(bool value);
	void hover(bool on) override;
	void showPopupWindow(const Point & cursorPosition) override;
	void showAll(Canvas & to) override;
	void show(Canvas & to) override;
};

/// The leather panel of a hero, with room for the title that the original picture lacks.
class HeroPanelBackground : public CIntObject
{
	std::vector<std::shared_ptr<CPicture>> parts;

public:
	/// Leaves out the outer line of the picture where the inset is 1.
	HeroPanelBackground(PlayerColor owner, int inset);
};

class HeroInfoBasicPanel : public BattleSidePanel //extracted from InfoWindow to fit better as non-popup embed element
{
private:
	std::shared_ptr<HeroPanelBackground> background;
	std::shared_ptr<HeroBattleStatusArea> battleStatus;
	std::shared_ptr<LRClickableAreaWText> spellPointsArea;
	std::vector<std::shared_ptr<CLabel>> labels;
	std::vector<std::shared_ptr<CAnimImage>> icons;
	std::shared_ptr<BattleHeroTitle> title;
	bool showBattleStatus = false;

public:
	HeroInfoBasicPanel(const InfoAboutHero & hero, const Point * position, bool initializeBackground = true,
		bool showBattleStatus = false);

	void initializeData(const InfoAboutHero & hero);
	void update(const InfoAboutHero & updatedInfo);
	void setBattleStatus(const std::vector<CombatStatusEntry> & entries,
		bool normalHeroActionAvailable, bool showNormalHeroAction, const HeroStanceStatus & stance);
	int battleStatusHeight() const;
	void setBattleStatusRenderDuringShow(bool value);
};

class HeroInfoWindow : public CWindowObject
{
private:
	std::shared_ptr<HeroPanelBackground> panelBackground;
	std::shared_ptr<HeroInfoBasicPanel> content;

public:
	HeroInfoWindow(const InfoAboutHero & hero, const Point * position);
};
