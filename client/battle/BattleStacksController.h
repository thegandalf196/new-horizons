/*
 * BattleStacksController.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "../../lib/Rect.h"
#include "../../lib/battle/UnitShieldState.h"

#include "BattleStackColorPresentation.h"
#include "StackInfoPanelHoverState.h"
#include "FrozenApplicationFeedback.h"
#include "../widgets/LeadershipEfficiencyPresentation.h"

#include "../../lib/constants/EntityIdentifiers.h"

#include <map>
#include <optional>
#include <set>

class BattleHex;
class BattleHexArray;
class BattleAction;
class CStack;
class CSpell;
class SpellID;
struct SetStackEffect;
class Point;

struct StackAttackedInfo;
struct StackAttackInfo;

class ColorFilter;
class Canvas;
class BattleInterface;
class BattleAnimation;
class CreatureAnimation;
class BattleAnimation;
class BattleRenderer;
class IImage;

/// Class responsible for handling stacks in battle
/// Handles ordering of stacks animation
/// As well as rendering of stacks, their amount boxes
/// And any other effect applied to stacks
class BattleStacksController
{
	BattleInterface & owner;

	std::shared_ptr<IImage> amountNormal;
	std::shared_ptr<IImage> amountNegative;
	std::shared_ptr<IImage> amountPositive;
	std::shared_ptr<IImage> amountEffNeutral;

	/// currently displayed animations <anim, initialized>
	std::vector<BattleAnimation *> currentAnimations;

	/// currently active color effects on stacks, in order of their addition (which corresponds to their apply order)
	std::vector<BattleStackFilterEffect> stackFilterEffects;

	/// animations of creatures from fighting armies (order by BattleInfo's stacks' ID)
	std::map<int32_t, std::shared_ptr<CreatureAnimation>> stackAnimation;
	/// effective creature identity used to load each unit's current sprite
	std::map<uint32_t, CreatureID> stackAnimationCreature;
	/// unit IDs whose form sprite will be refreshed after the current animation sequence
	std::set<uint32_t> stackAnimationsAwaitingFormRefresh;

	/// <creatureID, if false reverse creature's animation> //TODO: move it to battle callback
	std::map<int, bool> stackFacingRight;

	/// Stacks have amount box hidden due to ongoing animations
	std::set<int> stackAmountBoxHidden;

	/// units already given a removal fade-out, so a second removal call-in doesn't restart it
	std::set<uint32_t> fadingStacks;

	/// values shown for a stack while its hit animation is staged but has not played yet
	struct DisplayedStackSnapshot
	{
		int32_t count;
		int64_t availableHealth;
		std::shared_ptr<IImage> amountBox;
		battle::ShieldSnapshot shields;
	};
	std::map<uint32_t, DisplayedStackSnapshot> displayedStackSnapshot;
	/// where a pulled stack is still shown although the rules have already moved it
	std::map<uint32_t, BattleHex> heldStackHex;
	std::map<uint32_t, leadershipPresentation::ReadoutCache> leadershipReadouts;
	struct FrozenShatterFeedback
	{
		Rect bounds;
		uint32_t elapsedMilliseconds = 0;
	};
	std::map<uint32_t, FrozenShatterFeedback> frozenShatterFeedback;
	newHorizonsFrozenPresentation::ApplicationFeedback frozenApplicationFeedback;

	/// currently active stack; nullptr - no one
	const CStack *activeStack;

	/// stack represented in the info panel, retained while the cursor enters that panel
	std::optional<uint32_t> stackInfoUnitId;
	newHorizonsBattleStatus::StackInfoPanelHoverRetention stackInfoPanelRetention;

	/// stacks or their battle queue images below mouse pointer (multiple stacks possible while spellcasting), used for border animation
	std::vector<const CStack *> mouseHoveredStacks;

	///when animation is playing, we should wait till the end to make the next stack active; nullptr of none
	const CStack *stackToActivate;

	/// for giving IDs for animations
	ui32 animIDhelper;

	bool stackNeedsAmountBox(const CStack * stack) const;
	void showStackAmountBox(Canvas & canvas, const CStack * stack);
	void showLeadershipEfficiency(Canvas & canvas, const CStack * stack,
		const Point & boxPosition, int counterWidth, int counterHeight, int displayedCount);
	BattleHex getStackCurrentPosition(const CStack * stack) const;
	/// The hex a stack stands in on screen: its own, or the held one.
	BattleHex getShownStackHex(const CStack * stack) const;

	void lockStackAmountBox(const CStack * stack);
	void unlockStackAmountBox(uint32_t stackID);
	int32_t getDisplayedStackAmount(const CStack * stack) const;
	int64_t getDisplayedStackHealth(const CStack * stack) const;
	std::shared_ptr<IImage> getDisplayedStackAmountBox(const CStack * stack);

	std::shared_ptr<IImage> getStackAmountBox(const CStack * stack);

	void removeExpiredColorFilters();

	void initializeBattleAnimations();
	void tickFrameBattleAnimations(uint32_t msPassed);

	void updateBattleAnimations(uint32_t msPassed);

	std::vector<const CStack *> selectHoveredStacks();

	bool shouldAttackFacingRight(const CStack * attacker, const CStack * defender);
	void applyStackCreatureFormRefresh(const CStack * stack);

	void stageAerialExcursion(const StackAttackInfo & info);
	bool stageRangedChainHop(const StackAttackInfo & info);
	void queueInjuryAnimation(const StackAttackedInfo & attackedInfo);
	void stageAddedStackAppearance(const CStack * stack, bool instant);

	Point stackAmountBoxPosition(const CStack * stack) const;

public:
	BattleStacksController(BattleInterface & owner);
	/// Where the stack's count box is drawn on the battlefield, in its own coordinates.
	Rect stackAmountBoxArea(const CStack * stack);

	bool shouldRotate(const CStack * stack, const BattleHex & oldPos, const BattleHex & nextHex) const;
	bool facingRight(const CStack * stack) const;

	void stackReset(const CStack * stack);
	void refreshStackCreatureForm(const CStack * stack);
	void refreshAllStackCreatureForms();
	void stackEffectsSet(const SetStackEffect & packet);
	void stackAdded(const CStack * stack, bool instant); //new stack appeared on battlefield
	void stackRemoved(uint32_t stackID); //stack disappeared from batlefiled
	void stackActivated(const CStack *stack); //active stack has been changed
	void stackMoved(const CStack *stack, const BattleHexArray & destHex, int distance); //stack with id number moved to destHex
	void stackTeleported(const CStack *stack, const BattleHexArray & destHex, int distance); //stack with id number moved to destHex
	void stacksAreAttacked(std::vector<StackAttackedInfo> attackedInfos); //called when a certain amount of stacks has been attacked
	void stackAttacking(const StackAttackInfo & info); //called when stack with id ID is attacking something on hex dest

	void startAction(const BattleAction & action);
	void endAction(const BattleAction & action);

	void clearActiveStack();
	void clearPresentationSnapshots();
	/// Keep the stack's place on screen until its queued slide has carried it over.
	void holdStackHex(const CStack * stack, const BattleHex & hex);
	void releaseStackHex(const CStack * stack);

	void deactivateStack(); //copy activeStack to stackToActivate, then set activeStack to nullptr to temporary disable current stack

	void activateStack(); //copy stackToActivate to activeStack to enable controls of the stack

	void setActiveStack(const CStack *stack);

	void showAliveStack(Canvas & canvas, const CStack * stack);
	void showStack(Canvas & canvas, const CStack * stack);

	void updateHoveredStacks(uint32_t msPassed);

	void collectRenderableObjects(BattleRenderer & renderer);

	/// Adds new color filter effect targeting stack
	/// Effect will last as long as stack is affected by specified spell (unless effect is persistent)
	/// If effect from same (target, source) already exists, it will be updated
	void setStackColorFilter(const ColorRGBA & effect, uint8_t transparency, const CStack * target, const CSpell *source, bool persistent);
	void addNewAnim(BattleAnimation *anim); //adds new anim to pendingAnims

	/// Uses the same pre-hit snapshot as count and HP while an animation is staged.
	battle::ShieldSnapshot getDisplayedStackShields(const CStack * stack) const;
	const CStack* getActiveStack() const;
	const std::vector<uint32_t> getHoveredStacksUnitIds() const;

	void tick(uint32_t msPassed);

	/// returns position of animation needed to place stack in specific hex
	Point getStackPositionAtHex(const BattleHex & hexNum, const CStack * creature) const;

	friend class BattleAnimation; // for exposing pendingAnims/creAnims/creDir to animations
};
