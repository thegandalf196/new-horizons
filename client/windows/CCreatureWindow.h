/*
 * CCreatureWindow.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/bonuses/Bonus.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../widgets/MiscWidgets.h"
#include "CWindowObject.h"
#include "HeroChoiceWindow.h"
#include "CreatureBonusStatusPresentation.h"
#include "CreatureStatLayout.h"

class CCreature;
class CCommanderInstance;
class CStackInstance;
class CStack;
class UpgradeInfo;
class CGHeroInstance;
class AFactionMember;
class IGameInfoCallback;
namespace battle { struct ShootingRange; }

class UnitView;
class CTabbedInt;
class CButton;
class CMultiLineLabel;
class CListBox;
class CCreaturePic;
class CPicture;
class CAnimImage;
class CArtPlace;
class CCommanderArtPlace;
class LRClickableArea;
class GraphicalPrimitiveCanvas;
class CFilledTexture;
class CSlider;
class CGStatusBar;

class CCommanderSkillIcon : public LRClickableAreaWText //TODO: maybe bring commander skill button initialization logic inside?
{
	std::shared_ptr<CIntObject> object; // passive object that will be used to determine clickable area
	bool isMasterAbility; // refers to WoG abilities obtainable via combining master skills (for example attack + speed unlocks shoot)
	bool isSelected; // used only for programmatically created border around selected "master abilities"
public:
	CCommanderSkillIcon(std::shared_ptr<CIntObject> object_, bool isMasterAbility_, std::function<void()> callback);

	std::function<void()> callback;

	void clickPressed(const Point & cursorPosition) override;

	void setObject(std::shared_ptr<CIntObject> object);
	void select();
	void deselect(); //TODO: consider using observer pattern instead?
	bool getIsMasterAbility();

	void show(Canvas &to) override;
};

class CStackWindow : public CWindowObject, public IHeroChoiceWindow
{
	using BonusInfo = creatureBonusStatusPresentation::Row;

	class CWindowSection : public CIntObject
	{
	private:
		std::shared_ptr<CPicture> background;
	protected:
		CStackWindow * parent;
	public:
		CWindowSection(CStackWindow * parent, const ImagePath & backgroundPath, int yOffset);
	};

	class ActiveSpellsSection : public CWindowSection
	{
		std::vector<std::shared_ptr<CAnimImage>> spellIcons;
		std::vector<std::shared_ptr<CIntObject>> physicalStatusIcons;
		std::vector<std::shared_ptr<LRClickableAreaWText>> clickableAreas;
		std::vector<std::shared_ptr<CLabel>> labels;
	public:
		ActiveSpellsSection(CStackWindow * owner, int yOffset);
	};

	/// Presentation-only indicators for the authoritative New Horizons Order
	/// snapshot. These are deliberately separate from active spell bonuses:
	/// Orders have no duration counters and cannot be dispelled.
	class OrderIndicatorsSection : public CWindowSection
	{
		std::vector<std::shared_ptr<CAnimImage>> orderIcons;
		std::vector<std::shared_ptr<LRClickableAreaWText>> clickableAreas;
		std::vector<std::shared_ptr<CLabel>> labels;
	public:
		OrderIndicatorsSection(CStackWindow * owner, int yOffset, const CStack * stack);
	};

	class TrainingSection : public CWindowSection
	{
		std::vector<std::shared_ptr<CPicture>> backgrounds;
		std::vector<std::shared_ptr<CMultiLineLabel>> labels;
	public:
		TrainingSection(CStackWindow * owner, int yOffset);
	};

	class BonusLineSection : public CWindowSection
	{
		std::array<std::shared_ptr<CPicture>, 2> icon;
		std::array<std::shared_ptr<CAnimImage>, 2> itemIcon;
		std::array<std::shared_ptr<CMultiLineLabel>, 2> description;
		std::array<std::shared_ptr<GraphicalPrimitiveCanvas>, 2> frame;
		std::array<std::vector<std::shared_ptr<CLabel>>, 2> bonusSource;
		std::array<std::shared_ptr<LRClickableAreaWText>, 2> abilityHelp;
	public:
		BonusLineSection(CStackWindow * owner, size_t lineIndex);
	};

	class BonusesSection : public CWindowSection
	{
		std::shared_ptr<CListBox> lines;
	public:
		BonusesSection(CStackWindow * owner, int yOffset, std::optional<size_t> preferredSize = std::optional<size_t>());
	};

	class ButtonsSection : public CWindowSection
	{
		std::shared_ptr<CButton> dismiss;
		std::shared_ptr<CButton> encyclopedia;
		std::array<std::shared_ptr<CButton>, 3> upgrade;// no more than 3 buttons - space limit
		std::shared_ptr<CButton> exit;
		std::shared_ptr<CButton> later;
	public:
		ButtonsSection(CStackWindow * owner, int yOffset);
	};

	class CommanderMainSection : public CWindowSection
	{
		std::vector<std::shared_ptr<CCommanderSkillIcon>> skillIcons;
		std::vector<std::shared_ptr<CCommanderArtPlace>> artifacts;

		std::shared_ptr<CPicture> abilitiesBackground;
		std::shared_ptr<CListBox> abilities;

		std::shared_ptr<CButton> leftBtn;
		std::shared_ptr<CButton> rightBtn;
	public:
		CommanderMainSection(CStackWindow * owner, int yOffset);
	};

	class MainSection : public CWindowSection
	{
		using EStat = creatureStatLayout::Stat;

		std::shared_ptr<CCreaturePic> animation;
		std::shared_ptr<CPicture> deadCommanderOverlay;
		std::shared_ptr<LRClickableArea> animationArea;
		std::shared_ptr<CLabel> name;
		std::array<std::shared_ptr<CIntObject>, creatureStatLayout::STAT_COUNT> statIcons;
		std::shared_ptr<CPicture> icons;
		std::shared_ptr<MoraleLuckBox> morale;
		std::shared_ptr<MoraleLuckBox> luck;
		std::shared_ptr<CIntObject> elementalResistances;
		std::shared_ptr<LRClickableAreaWText> rankArea;
		std::shared_ptr<LRClickableAreaWText> leadershipArea;
		std::shared_ptr<LRClickableAreaWText> leadershipEfficiencyArea;
		std::shared_ptr<LRClickableAreaWText> defenseArea;
		std::shared_ptr<LRClickableAreaWText> damageArea;
		std::shared_ptr<LRClickableAreaWText> rangeArea;
		std::array<std::shared_ptr<LRClickableAreaWText>, 4> supplementalAreas;
		std::array<std::shared_ptr<LRClickableAreaWText>, 2> attackAreas;
		std::optional<int> leadershipEfficiencyPercent;

		std::vector<std::shared_ptr<CLabel>> stats;

		std::shared_ptr<CAnimImage> expRankIcon;
		std::shared_ptr<CIntObject> expArea;
		std::shared_ptr<CLabel> expLabel;
		bool showNewHorizonsStats = false;
		/// False in No Leadership matches: the Leadership rows are omitted, not blanked.
		bool showLeadershipRows = true;
		/// The Resistance rules apply: Melee / Ranged Attack and three Resistance rows.
		bool resistanceRules = false;

		void initializeStatMetadata();
		void applyResistanceRules(const CStack * battleStack, const CGHeroInstance * hero);
		void addAttackReadout(const CCreature & creature, const AFactionMember & subject, bool shooter);
		void initializeStatIcons(bool showLeadership, bool showRank);
		void addUnitStats(const CCreature & creature, const CStackInstance & armyStack, const CStack * battleStack, int damageMultiplier);
		void addSupplementalStats(const CStackInstance & armyStack, const CStack * battleStack, const CGHeroInstance * hero);
		void addStatLabel(EStat index, int64_t value1, int64_t value2);
		void addStatLabel(EStat index, int64_t value);
		void addStatLabel(EStat index, const std::string & value);
		/// The row's name and this value fit side by side with a clear gap.
		bool statValueFits(EStat index, const std::string & value) const;
		void addDamageReadout(int64_t minimum, int64_t maximum, const CStack & battleStack);
		void addRangeReadout(const battle::ShootingRange & range);
		void addDefenseReadout(const AFactionMember & creature, const AFactionMember & subject, bool ranged);
		void addLeadershipReadout(int rowY, const CGHeroInstance * hero,
			const CStack * stack, CreatureID creature, int64_t count);
		void addHardLeadershipReadout(int rowY, const CGHeroInstance & hero, CreatureID creature, int64_t count);
		void drawLeadershipBadge(Canvas & canvas);
		size_t statRow(EStat index) const;
		int statIconY(EStat index) const;
		/// Row of each stat in the New Horizons layout; NO_ROW for one the creature does not use.
		std::array<size_t, creatureStatLayout::STAT_COUNT> rows{};
		static std::array<bool, creatureStatLayout::STAT_COUNT> usedStats(const CStackWindow * owner, bool showRank,
			bool showLeadershipRows);
		static int extraStatRows(const CStackWindow * owner, bool showNewHorizonsStats, bool showRank, bool showLeadershipRows);

		void initializePortrait();
		void initializeExperience(bool showExp, bool showArt);
		static ImagePath getBackgroundName(bool showExp, bool showArt, bool showNewHorizonsStats, bool showRank,
			bool showLeadershipRows, int extraRows);

		std::array<std::string, creatureStatLayout::STAT_COUNT> statNames;
		std::array<std::string, creatureStatLayout::STAT_COUNT> statFormats;
	public:
		MainSection(CStackWindow * owner, int yOffset, bool showExp, bool showArt, bool showNewHorizonsStats, bool showRank,
			bool showLeadershipRows);
		void show(Canvas & canvas) override;
		void showAll(Canvas & canvas) override;
	};

	class StackExperienceDetailsWindow;


	std::shared_ptr<CFilledTexture> background;

	std::shared_ptr<CArtPlace> stackArtifact;
	std::shared_ptr<CButton> stackArtifactButton;


	std::unique_ptr<UnitView> info;
	std::unique_ptr<CStackInstance> fakeNode;
	std::vector<BonusInfo> activeBonuses;
	size_t activeTab;
	std::shared_ptr<CTabbedInt> commanderTab;

	std::map<size_t, std::shared_ptr<CButton>> switchButtons;

	std::shared_ptr<CWindowSection> mainSection;
	std::shared_ptr<CWindowSection> trainingSection;
	std::shared_ptr<CWindowSection> activeSpellsSection;
	std::shared_ptr<CWindowSection> orderIndicatorsSection;
	std::shared_ptr<CWindowSection> commanderMainSection;
	std::shared_ptr<CWindowSection> commanderBonusesSection;
	std::shared_ptr<CWindowSection> bonusesSection;
	std::shared_ptr<CWindowSection> buttonsSection;

	std::shared_ptr<CCommanderSkillIcon> selectedIcon;
	si32 selectedSkill;

	void setSelection(si32 newSkill, std::shared_ptr<CCommanderSkillIcon> newIcon);
	std::shared_ptr<CIntObject> switchTab(size_t index);

	void removeStackArtifact(ArtifactPosition pos);

	void resolveCategory();
	void initSections();
	void initBonusesSection();
	void initBonusesList();
	void appendInnateAbilityCards(const CStack * stack, const CStackInstance * strategic, const CCreature * creature);
	void submitSelection();

	void init();
	void initCommanderLevelUpData(const CCommanderInstance * commander, const std::vector<ui32> & skills, const std::function<void(ui32)> & callback);
	void showStackExperienceDetailsWindow();

	std::string getCommanderSkillDescription(int skillIndex, int skillLevel);

public:
	// for battles
	CStackWindow(const CStack * stack, bool popup);

	// for non-existing stacks, e.g. recruit screen
	CStackWindow(const CCreature * creature, bool popup, const IGameInfoCallback * categoryContext = nullptr);

	// for normal stacks in armies
	CStackWindow(const CStackInstance * stack, bool popup);
	CStackWindow(const CStackInstance * stack, std::function<void()> dismiss, const UpgradeInfo & info, std::function<void(CreatureID)> callback);

	// for commanders & commander level-up dialog
	CStackWindow(const CCommanderInstance * commander, bool popup);
	CStackWindow(const CCommanderInstance * commander, std::vector<ui32> &skills, std::function<void(ui32)> callback);
	void updateCommanderLevelUpData(const CCommanderInstance * commander, std::vector<ui32> & skills, const std::function<void(ui32)> & callback);
	void setCloseOnSelection(bool value);
	void setChoiceID(QueryID id) { choice = id; }
	void postponeChoice();
	QueryID choiceID() const override { return choice; }
	void withdraw() override { CWindowObject::close(); }
	bool isCommanderLevelUpDialog() const;
	void close() override;

	void keyPressed(EShortcut key) override;
	~CStackWindow();

private:
	/// The hero choice that this window asks for, if it is a level-up dialog.
	QueryID choice = QueryID::NONE;
	bool closeOnSelection = true;
	bool selectionSubmitted = false;
};
