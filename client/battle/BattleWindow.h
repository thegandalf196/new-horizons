/*
 * BattleWindow.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../gui/CIntObject.h"
#include "../gui/InterfaceObjectConfigurable.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/PossiblePlayerBattleAction.h"
#include <functional>

class CStack;
class CGTownInstance;

class CButton;
class CLabel;
class BattleInterface;
class BattleConsole;
class BattleRenderer;
class StackQueue;
class TurnTimerWidget;
class HeroInfoBasicPanel;
class HeroBattleStatusArea;
class StackInfoBasicPanel;
class QuickSpellPanel;
class UnitActionPanel;
class BattleTargetSelectionPanel;

/// GUI object that handles functionality of panel at the bottom of combat screen
class BattleWindow : public InterfaceObjectConfigurable
{
	BattleInterface & owner;

	std::shared_ptr<StackQueue> queue;
	std::shared_ptr<BattleConsole> console;
	std::shared_ptr<CButton> ordersButton;
	std::shared_ptr<BattleTargetSelectionPanel> battleTargetSelectionPanel;
	std::shared_ptr<HeroInfoBasicPanel> attackerHeroWindow;
	std::shared_ptr<HeroInfoBasicPanel> defenderHeroWindow;
	std::shared_ptr<HeroBattleStatusArea> attackerHeroStatus;
	std::shared_ptr<HeroBattleStatusArea> defenderHeroStatus;
	std::shared_ptr<StackInfoBasicPanel> attackerStackWindow;
	std::shared_ptr<StackInfoBasicPanel> defenderStackWindow;

	std::shared_ptr<QuickSpellPanel> quickSpellWindow;
	std::shared_ptr<UnitActionPanel> unitActionWindow;

	std::shared_ptr<TurnTimerWidget> attackerTimerWidget;
	std::shared_ptr<TurnTimerWidget> defenderTimerWidget;

	/// button press handling functions
	void bOptionsf();
	void bSurrenderf();
	void bFleef();

	/// true if the player's hero in this battle is essential to the scenario, so losing it (retreat/surrender) ends the game
	bool ownHeroLossEndsScenario() const;
	void bAutofightf();
	void bSpellf();
	void bOrdersf();
	void bWaitf();
	void bDefencef();
	void bConsoleUpf();
	void bConsoleDownf();
	void bTacticNextStack();
	void bTacticPhaseEnd();
	void bOpenActiveUnit();
	void bOpenHoveredUnit();

	/// functions for handling actions after they were confirmed by popup window
	void reallyFlee();
	void reallySurrender(bool allowMarketplaceOffer = true, bool marketplaceSaleFailed = false);
	void offerMarketplaceForSurrender();
	bool canOfferMarketplaceForSurrender() const;
	const CGTownInstance * findTownWithMarketplace() const;
	
	void useSpellIfPossible(int slot);

	/// flip battle queue visibility to opposite
	void toggleQueueVisibility();
	void createQueue();

	/// flip a boolean battle display setting (hex grid / mouse shadow / movement shadow)
	void toggleBattleSetting(const std::string & name);

	/// flip visibility of the hovered-stack info panel
	void toggleStackInfoWindowsVisibility();

	void toggleStickyHeroWindowsVisibility();
	void toggleStickyQuickSpellVisibility();
	void createStickyHeroInfoWindows();
	void refreshHeroBattleStatus(BattleSide side);
	/// Double Cast follow-up cue: spellbook button highlight and one log line per offer.
	void updateDoubleCastCue();
	uint32_t announcedDoubleCastOffer = 0;
	bool doubleCastCueShown = false;
	bool ambushWaitArtShown = false; ///< Sylvan Ambush Wait button art is loaded.
	bool holdingDefendArtShown = false; ///< Holding battlement Defend button art is loaded.
	int heroBattleStatusHeight(BattleSide side) const;
	void createQuickSpellWindow();
	void createTimerInfoWindows();

	std::shared_ptr<BattleConsole> buildBattleConsole(const JsonNode &) const;

	bool onlyOnePlayerHuman;

	bool hasSpaceForQuickActions() const;
	bool quickActionsPanelActive() const;
	bool placeInfoWindowsOutside() const;
	int outsideColumnHeight() const;
	int outsideColumnTop() const;

public:
	BattleWindow(BattleInterface & owner );

	/// Opens the unchanged spellbook path, bypassing the NH hero-action chooser.
	void openSpellbook();

	/// Closes window once battle finished
	void close();

	/// Toggle StackQueue visibility
	void hideQueue();
	void showQueue();

	/// Toggle permanent hero info windows visibility (HD mod feature)
	void hideStickyHeroWindows();
	void showStickyHeroWindows();

	/// Toggle permanent quickspell windows visibility
	void hideStickyQuickSpellWindow();
	void showStickyQuickSpellWindow();

	/// Event handler for netpack changing hero mana points
	void heroManaPointsChanged(const CGHeroInstance * hero);

	/// block all UI elements when player is not allowed to act, e.g. during enemy turn
	void blockUI(bool on);

	/// Refresh queue after turn order changes
	void updateQueue();

	// Set positions for hero & stack info window
	void setPositionInfoWindow();

	/// Refresh sticky variant of hero info window after spellcast, side same as in BattleSpellCast::side
	void updateHeroInfoWindow(uint8_t side, const InfoAboutHero & hero);

	/// Refresh read-only faction indicators from authoritative battle state.
	void updateHeroBattleStatus();

	/// Refresh sticky variant of hero info window after spellcast, side same as in BattleSpellCast::side
	void updateStackInfoWindow(const CStack * stack);
	/// Refresh the current hovered stack's transient Defend status after battle state updates.
	void refreshHoveredStackStatus(const CStack * stack);
	/// True while the cursor is over either visible stack-information panel.
	bool cursorOverStackInfoWindow() const;
	bool hasStackInfoWindow() const;

	/// Get mouse-hovered battle queue unit ID if any found
	std::optional<uint32_t> getQueueHoveredUnitId();
	/// Height the embedded queue covers at the top of the battlefield, or 0
	int embeddedQueueHeight() const;

	void activate() override;
	void deactivate() override;
	void keyPressed(EShortcut key) override;
	bool captureThisKey(EShortcut key) override;
	void clickPressed(const Point & cursorPosition) override;
	void show(Canvas & to) override;
	void showAll(Canvas & to) override;
	void onScreenResize() override;

	/// Toggle UI to displaying tactics phase
	void tacticPhaseStarted(bool localController = true);

	/// Toggle UI to displaying battle log in place of tactics UI
	void tacticPhaseEnded();
	/// Viewport-centered, scrollable complete effect-exchange confirmation.
	void showRealityWarpPreview(const std::string & text, std::function<void()> confirm,
		std::function<void()> cancel);

	/// Set possible alternative options to fill unit actions panel
	void setPossibleActions(const std::vector<PossiblePlayerBattleAction> & allActions);
	void clearUnitActionSelection();

	/// Keep the shared ordered-target/placement panel and shortcuts synchronized.
	void updateBattleTargetSelectionControls();

	/// ends battle with autocombat
	void endWithAutocombat();
	/// Hands a confirmed early end-with-autocombat request over at the player's activation.
	void resumeEndWithAutocombat();

private:
	/// Confirms ending with autocombat; a confirmation made before the player's turn waits for it.
	void confirmEndWithAutocombat();
	void startEndWithAutocombat();
	void endOpeningWithKey(EShortcut key);
	bool endWithAutocombatPending = false;
};
