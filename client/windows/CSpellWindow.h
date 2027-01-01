/*
 * CSpellWindow.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CWindowObject.h"
#include "../widgets/IVideoHolder.h"
#include "../../lib/spells/SpellEffectPreview.h"
#include "SpellbookEntryGlyphs.h"

struct SpellCostBreakdown;

class CGHeroInstance;
class CSpell;

class IImage;
class CAnimImage;
class CPicture;
class CLabel;
class CGStatusBar;
class CPlayerInterface;
class CSpellWindow;
class CTextInput;
class TransparentFilledRectangle;
class CToggleButton;
class CButton;
class VideoWidgetOnce;
class LRClickableAreaWText;
class SpellbookPrayers;
struct SpellbookPrayerChoice;

/// The spell window
class CSpellWindow : public CWindowObject, public IVideoHolder
{
	class SpellArea : public CIntObject
	{
		const CSpell * mySpell;
		int schoolLevel; //range: 0 none, 3 - expert
		bool schoolLocked;
		bool divineMandateLocked = false;
		bool doubleCastLocked = false;
		std::string schoolRequirementText;
		std::string divineMandateRequirementText;
		CSpellWindow * owner;
		std::shared_ptr<CAnimImage> image;
		std::shared_ptr<CAnimImage> schoolBorder;
		std::shared_ptr<CLabel> name;
		std::shared_ptr<CLabel> effect;
		newHorizonsMagic::SpellEffectPreview effectPreview;
		SpellCostBreakdown refreshReadout();
		std::shared_ptr<CLabel> cost;
		bool useCompactLayout = false;
		bool displayedUnavailable = false;
		bool displayedBypassMR = false;
		SpellSchool displayedSchool = SpellSchool::NONE;
		spellbookGlyphs::EffectGlyph displayedEffectGlyph = spellbookGlyphs::EffectGlyph::NONE;
		int displayedCostWidth = 0;
		int displayedEffectWidth = 0;
	public:
		SpellArea(Rect pos, CSpellWindow * owner);
		~SpellArea();
		void setSpell(const CSpell * spell);

		void clickPressed(const Point & cursorPosition) override;
		void showPopupWindow(const Point & cursorPosition) override;
		void hover(bool on) override;
		void show(Canvas & to) override;
	};

	class InteractiveArea : public CIntObject
	{
		std::function<void()> onLeft;
		CSpellWindow * owner;

		std::string hoverText;
		std::string helpText;
		bool spellPointsHelp = false;
	public:
		void clickPressed(const Point & cursorPosition) override;
		void showPopupWindow(const Point & cursorPosition) override;
		void hover(bool on) override;

		InteractiveArea(const Rect &myRect, const std::function<void()> & funcL, int helpTextId, CSpellWindow * _owner);
		InteractiveArea(const Rect &myRect, const std::function<void()> & funcL, std::string textId, CSpellWindow * _owner);
		InteractiveArea(const Rect &myRect, const std::function<void()> & funcL,
			std::string hover, std::string help, CSpellWindow * owner);
	};

	std::shared_ptr<CPicture> leftCorner;
	std::shared_ptr<CPicture> rightCorner;

	// clickable page-turn areas
	std::shared_ptr<InteractiveArea> leftCornerArea;
	std::shared_ptr<InteractiveArea> rightCornerArea;

	std::shared_ptr<CAnimImage> schoolTab;
	std::shared_ptr<CPicture> schoolTabPanel;
	std::shared_ptr<CPicture> allSchoolsInactive;
	std::shared_ptr<CPicture> allSchoolsSelected;
	std::vector<std::shared_ptr<CAnimImage>> schoolTabCustom;
	std::shared_ptr<CPicture> schoolTabAnyDisabled;
	std::shared_ptr<CAnimImage> schoolPicture;
	std::shared_ptr<CPicture> schoolPictureCustom;
	std::shared_ptr<CAnimImage> prayerTab;
	std::shared_ptr<SpellbookPrayers> prayerCatalogue;
	bool prayerCatalogueSelected = false;
	/// Choosing a committed Order's prayer: the book is locked to the Prayers bookmark.
	std::shared_ptr<SpellbookPrayerChoice> prayerChoice;

	std::array<std::shared_ptr<SpellArea>, 24> spellAreas;
	std::shared_ptr<CLabel> mana;
	std::shared_ptr<CGStatusBar> statusBar;
	std::shared_ptr<CLabel> adventureSpellDailyStatusLabel;
	std::shared_ptr<LRClickableAreaWText> adventureSpellDailyStatusHelp;

	std::vector<std::shared_ptr<InteractiveArea>> interactiveAreas;

	std::shared_ptr<CTextInput> searchBox;
	std::shared_ptr<TransparentFilledRectangle> searchBoxRectangle;
	std::shared_ptr<CLabel> searchBoxDescription;

	std::shared_ptr<CToggleButton> showAllSpells;
	std::shared_ptr<CLabel> showAllSpellsDescription;

	std::shared_ptr<VideoWidgetOnce> video;

	bool isBigSpellbook;
	int spellsPerPage;
	int offL;
	int offR;
	int offRM;
	int offT;
	int offB;

	// One book-local view feeds sorting, filtering and page counts together.
	// These classifications are presentation data, never gameplay mutations.
	std::vector<SpellSchool> availableSchools;
	// Copied context admission, independent of possession/mana/map bans.
	std::set<SpellID> rosterSpellIDs;
	std::map<SpellID, std::set<SpellSchool>> spellSchools;
	std::map<SpellID, int> spellLevels;
	std::vector<SpellSchool> schoolNavigation;
	bool usesLegacyTabs = true;

	void readSchoolContext();
	void prepareSchoolNavigation();
	void createSchoolBookmarks();
	void createSchoolBookmarkAreas();
	void createPrayerCatalogue();
	bool showPrayerCatalogue();
	void selectPrayers();
	void navigateSpellbookTabs(bool down);

	std::map<SpellSchool, int> sitesPerTabAdv;
	std::map<SpellSchool, int> sitesPerTabBattle;

	const int MAX_CUSTOM_SPELL_SCHOOLS = 5;
	const int MAX_CUSTOM_SPELL_SCHOOLS_BIG = 6;
	std::vector<SpellSchool> customSpellSchools;

	bool battleSpellsOnly; //if true, only battle spells are displayed; if false, only adventure map spells are displayed
	SpellSchool selectedTab;
	int currentPage; //changes when corners are clicked
	std::vector<const CSpell *> mySpells; //all spels in this spellbook

	const CGHeroInstance * myHero; //hero whose spells are presented
	CPlayerInterface * myInt;

	void processSpells();
	void searchInput();
	void computeSpellsPerArea(); //recalculates spellAreas::mySpell
	void updateAdventureSpellDailyStatus();
	bool isAdventureSpellUsedToday(SpellID spell) const;
	bool canUseSpellForCurrentDivineMandateFollowup(SpellID spell) const;
	std::string currentDivineMandateFollowupText() const;
	std::string spellActionOpportunityText(SpellID spell) const;
	/// In battle, what a damage spell with no target (Armageddon) would do to each side.
	std::string massSpellForecastText(SpellID spell) const;
	/// Double Cast: the open follow-up offer cannot repeat its first spell.
	bool repeatsDoubleCastSpell(SpellID spell) const;
	/// Why the current follow-up cannot pay for this spell; empty when it can.
	std::string followUpRefusalText(SpellID spell) const;

	void setSchoolImages(SpellSchool school);

	void setCurrentPage(int value);
	void turnPageLeft();
	void turnPageRight();

	void onVideoPlaybackFinished() override;

	bool openOnBattleSpells;
	std::function<void(SpellID)> onSpellSelect; //external processing of selected spell
	void closeSpellbook();

public:
	CSpellWindow(const CGHeroInstance * _myHero, CPlayerInterface * _myInt, bool openOnBattleSpells = true, const std::function<void(SpellID)> & onSpellSelect = nullptr);
	~CSpellWindow();

	/// Opens on the Prayers bookmark to choose a Chosen Prayers Order's (or
	/// Sermon's) prayer. False when this hero's book has no Prayers bookmark.
	bool choosePrayers(SpellbookPrayerChoice choice);
	void close() override;

	void fexitb();
	void closeForSpellSelection();
	void fadvSpellsb();
	void fbattleSpellsb();
	void toggleSearchBoxFocus();
	void fmanaPtsb();

	void fLcornerb();
	void fRcornerb();

	void selectSchool(SpellSchool school);
	int pagesWithinCurrentTab();

	void keyPressed(EShortcut key) override;

	void show(Canvas & to) override;
};
