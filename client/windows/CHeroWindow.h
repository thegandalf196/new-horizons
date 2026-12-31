/*
 * CHeroWindow.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CWindowWithArtifacts.h"

#include "../../lib/bonuses/IBonusBearer.h"

#include <vcmi/FactionMember.h>

class CGHeroInstance;
class HeroChoiceMarker;

class CButton;
class CHeroWindow;
class LClickableAreaHero;
class LRClickableArea;
class LRClickableAreaWText;
class LRClickableAreaWTextComp;
class CArtifactsOfHeroMain;
class MoraleLuckBox;
class CToggleButton;
class CToggleGroup;
class CGStatusBar;
class CTextBox;
class CGarrisonInt;
class CSlider;
class HeroClassNameArea;

/// Button which switches hero selection
class CHeroSwitcher : public CIntObject
{
	const CGHeroInstance * hero;
	std::shared_ptr<CAnimImage> image;
	CHeroWindow * owner;
public:
	void clickPressed(const Point & cursorPosition) override;

	CHeroSwitcher(CHeroWindow * owner_, Point pos_, const CGHeroInstance * hero_);
};

class CHeroWindow : public CStatusbarWindow, public IGarrisonHolder, public CWindowWithArtifacts
{
	std::shared_ptr<CLabel> name;
	std::shared_ptr<CLabel> title;
	std::shared_ptr<HeroClassNameArea> className;
	/// Shown left of the class once the hero has chosen a champion class; the level then has its own line.
	std::shared_ptr<CIntObject> championIcon;
	std::shared_ptr<CLabel> championLevel;

	std::shared_ptr<CAnimImage> banner;

	std::vector<std::shared_ptr<CHeroSwitcher>> heroList;
	std::shared_ptr<CPicture> listSelection;

	std::shared_ptr<LRClickableAreaWText> portraitArea;
	std::shared_ptr<LRClickableArea>     portraitWikiArea;
	std::shared_ptr<CAnimImage> portraitImage;
	std::shared_ptr<HeroChoiceMarker> choiceMarker;

	std::vector<std::shared_ptr<LRClickableAreaWTextComp>> primSkillAreas;
	std::vector<std::shared_ptr<CAnimImage>> primSkillImages;
	std::vector<std::shared_ptr<CLabel>> primSkillValues;

	std::shared_ptr<CLabel> expValue;
	std::shared_ptr<LRClickableAreaWText> expArea;

	std::shared_ptr<CLabel> manaValue;
	std::shared_ptr<LRClickableAreaWText> spellPointsArea;

	std::shared_ptr<LRClickableAreaWText> specArea;
	std::shared_ptr<CAnimImage> specImage;
	std::shared_ptr<CLabel> specName;
	std::shared_ptr<MoraleLuckBox> morale;
	std::shared_ptr<MoraleLuckBox> luck;
	std::vector< std::shared_ptr<CSecSkillPlace>> secSkills;
	std::vector<std::shared_ptr<CLabel>> secSkillNames;
	std::vector<std::shared_ptr<CLabel>> secSkillValues;
	std::shared_ptr<CSlider> secSkillSlider;

	std::shared_ptr<CButton> quitButton;
	std::shared_ptr<CTextBox> dismissLabel;
	std::shared_ptr<CButton> dismissButton;
	std::shared_ptr<CTextBox> questlogLabel;
	std::shared_ptr<CButton> questlogButton;
	std::shared_ptr<CButton> temporaryEffectsButton;
	std::shared_ptr<CButton> outfitButton;
	std::shared_ptr<CButton> commanderButton;
	std::shared_ptr<CButton> backpackButton;
	std::shared_ptr<CButton> demonicReserveButton;

	std::shared_ptr<CToggleButton> tacticsButton;
	std::shared_ptr<CToggleGroup> formations;
	std::shared_ptr<class OpeningStanceControl> openingStance;

	std::shared_ptr<CGarrisonInt> garr;
	std::shared_ptr<CArtifactsOfHeroMain> arts;

	std::vector<std::shared_ptr<CLabel>> labels;
	bool newHorizonsLayout = false;
	/// False in a No Leadership match: the stat row omits its Leadership cell.
	bool statRowLeadership = true;
	std::vector<std::shared_ptr<LRClickableAreaWText>> provisionalAbilityAreas;
	std::array<std::vector<std::shared_ptr<CLabel>>, 8> provisionalAbilityLabels;
	std::array<std::vector<std::shared_ptr<CAnimImage>>, 8> provisionalAbilityIcons;
	std::array<std::vector<std::shared_ptr<CIntObject>>, 8> lentPerkFrames;
	std::vector<std::shared_ptr<CIntObject>> capabilityIcons;
	std::shared_ptr<CLabel> movementValue;
	std::shared_ptr<CLabel> movementGrowthValue;
	std::shared_ptr<CLabel> commandValue;
	std::shared_ptr<CLabel> leadershipGrowthValue;
	std::shared_ptr<LRClickableAreaWText> commandArea;
	std::shared_ptr<CLabel> leadershipLabel;
	std::shared_ptr<CLabel> manaRegenLabel;
	std::shared_ptr<CLabel> manaRegenValue;
	std::shared_ptr<LRClickableAreaWText> manaRegenArea;
	std::shared_ptr<CLabel> visionLabel;
	std::shared_ptr<CLabel> visionValue;
	std::shared_ptr<LRClickableAreaWText> visionArea;
	std::shared_ptr<class HeroExperienceBar> xpProgressBar;
	std::shared_ptr<CAnimImage> leadershipImage;
	std::shared_ptr<CAnimImage> movementDynamicImage;
	std::shared_ptr<CLabel> movementDynamicLabel;
	std::shared_ptr<CPicture> manaOrbImage;
	std::shared_ptr<CPicture> manaRegenImage;
	std::shared_ptr<CPicture> visionImage;
	std::shared_ptr<CLabel> legacySiegeValue;
	std::shared_ptr<LRClickableAreaWText> movementArea;
	std::shared_ptr<LRClickableAreaWText> legacySiegeArea;
	std::shared_ptr<CLabel> supplyValue;
	std::shared_ptr<LRClickableAreaWText> supplyArea;
	std::shared_ptr<CTextBox> learnedPerksSummary;
	std::shared_ptr<CLabel> legacyLeadershipLabel;
	std::shared_ptr<CLabel> legacySiegeLabel;
	std::shared_ptr<CAnimImage> legacyLeadershipImage;
	std::shared_ptr<LRClickableAreaWText> legacyCommandArea;
	std::shared_ptr<CAnimImage> legacySiegeImage;
	std::shared_ptr<CAnimImage> legacyBoneCollectorImage;
	void addCommandIcon();
	void refreshCommandReadout();
	void refreshMiddlePaneReadout();
	void refreshMovementReadout();
	void configureStatRow();
	void hideLeadershipCell();
	void fitStatRow();
	void hideMovementReadout();
	void refreshLegacyCommandReadout();
	void alignAttributeReadouts();
	void configureNewHorizonsLayout();
	void restoreLegacyLayout();
	/// Shows the level and the class; returns whether the class had to be shortened.
	bool refreshClassLine(const std::string & fullTitle);
	void createHeroControls(const CGHeroInstance * hero);
	void createHeroSkillSlots(const CGHeroInstance * hero);
	void createHeroAttributes();
	void createHeroStatLabels();
	void refreshPrimarySkills();
	void refreshHeroReadout();
	void finishHeroLayout();
	void refreshLegacyReadouts();
	void refreshHeroTooltips();
	void refreshGarrisonAndArtifacts();
	void refreshSecondarySkills();
	void refreshPerkRow(size_t g, int offset);
	void refreshActionButtons();
	void refreshHero(bool refreshArtifactInteraction);
	void demonicReserveClicked();
	void refreshDemonicReserveVisibility();

public:
	const CGHeroInstance * curHero;

	CHeroWindow(const CGHeroInstance * hero);

	void updateArtifacts() override;
	void refreshCommandPresentation();
	void refreshOutfitButton();
	void keyPressed(EShortcut key) override;
	void onScreenResize() override;

	void dismissCurrent(); //dismissed currently displayed hero (curHero)
	void commanderWindow();
	void switchHero(); //changes displayed hero
	void updateGarrisons() override;
	bool holdsGarrison(const CArmedInstance * army) override;
	void createBackpackWindow();

	//friends
	friend class CPlayerInterface;
};
