/*
 * BattleInterface.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/battle/NewHorizonsAerialSupremacy.h"
#include "BattleConstants.h"
#include "OverflowSpellPresentation.h"

#include "../gui/CIntObject.h"

#include "../../lib/battle/BattleDisplacementCause.h"
#include "../../lib/battle/BattleHex.h"
#include "../../lib/battle/BattleUnitTurnReason.h"
#include "../../lib/battle/NewHorizonsHeroLuck.h"
#include "../../lib/spells/SpellAnimationItem.h"
#include "../../lib/ConditionalWait.h"
#include "NewHorizonsQueueActivationStatus.h"
#include <optional>
#include <utility>

class CCreatureSet;
class CGHeroInstance;
class CStack;
struct BattleResult;
struct BattleSpellCast;
struct BattleStackAttacked;
struct CObstacleInstance;
struct SetStackEffect;
class BattleAction;
class CGTownInstance;
struct CatapultAttack;
struct BattleTriggerEffect;
struct InfoAboutHero;
class ObstacleChanges;
class CPlayerBattleCallback;
class MetaString;

class BattleHero;
class BattleAnimation;
class Canvas;
class BattleResultWindow;
class StackQueue;
class CPlayerInterface;
struct BattleEffect;
class IImage;
class StackQueue;

class BattleProjectileController;
class BattleSiegeController;
class BattleObstacleController;
class BattleFieldController;
class BattleRenderer;
class BattleWindow;
class BattleStacksController;
class BattleActionsController;
class BattleEffectsController;
class BattleConsole;

/// Small struct which contains information about the id of the attacked stack, the damage dealt,...
struct StackAttackedInfo
{
	static StackAttackedInfo fromPacket(const BattleStackAttacked & hit,
		const CStack * defender, const CStack * attacker, bool ranged);
	const CStack *defender;
	const CStack *attacker;

	int64_t  damageDealt;
	uint32_t amountKilled;
	SpellID spellEffect;

	bool indirectAttack;
	bool focusMagicRanged = false;
	bool focusMagicConverted = false; //if true, stack was attacked indirectly - spell or ranged attack
	bool killed; //if true, stack has been killed
	bool rebirth; //if true, play rebirth animation after all
	bool cloneKilled;
	bool shattered = false; // authoritative physical-hit provenance, not marker loss
	bool replaySpellHit = false;
};

struct StackAttackInfo
{
	BattleHex rangedChainOrigin = BattleHex::INVALID;
	std::optional<newHorizonsAerialSupremacy::Excursion> aerialExcursion;
	const CStack *attacker;
	const CStack *defender;
	std::vector< const CStack *> secondaryDefender;

	SpellID spellEffect;
	BattleHex tile;

	bool indirectAttack;
	bool focusMagicRanged = false;
	bool focusMagicConverted = false;
	bool lucky;
	bool unlucky;
	bool deathBlow;
	bool playCustomAnimation;
};

/// Main class for battles, responsible for relaying information from server to various battle entities
class BattleInterface
{
	using AwaitingAnimationAction = std::function<void()>;

	struct AwaitingAnimationEvents {
		AwaitingAnimationAction action;
		EAnimationEvents event;
	};

	/// Conditional variables that are set depending on ongoing animations on the battlefield
	ConditionalWait ongoingAnimationsState;
	uint64_t animationStartGeneration = 0;

	/// List of events that are waiting to be triggered
	std::vector<AwaitingAnimationEvents> awaitingEvents;
	/// used during tactics mode, points to the interface of player with higher tactics (can be either attacker or defender in hot-seat), valid onloy for human players
	std::shared_ptr<CPlayerInterface> tacticianInterface;

	/// attacker interface, not null if attacker is human in our vcmiclient
	std::shared_ptr<CPlayerInterface> attackerInt;

	/// defender interface, not null if attacker is human in our vcmiclient
	std::shared_ptr<CPlayerInterface> defenderInt;

	/// if set to true, battle is still starting and waiting for intro sound to end / key press from player
	bool battleOpeningDelayActive;

	/// ID of ongoing battle
	BattleID battleID;
	newHorizonsQueueActivationStatus::Status queueActivationStatus;

	// Armed by the pre-apply StartAction callback, consumed only after acceptance.
	std::unique_ptr<BattleAction> pendingHeroOrderPresentation;
	int32_t pendingHeroOrderRound = -1;
	std::vector<uint32_t> pendingHeroOrderGrantIds;
	std::unique_ptr<BattleAnimation> heroOrderGesture;
	long long heroCueTraceScene = 0;
	uint64_t heroCueTraceOrdinal = 0;
	void presentAcceptedHeroOrder(const BattleAction & action);
	void presentHeroPositiveProcs(BattleSide side, bool luckyDay, bool erraticMana,
		bool druidicLuck, bool heroicSpirit, bool spell, int source,
		const newHorizonsHeroLuck::Receipt * luckReceipt = nullptr,
		const newHorizonsHeroLuck::Receipt * moraleReceipt = nullptr, uint32_t moraleGrantId = 0);

	void playIntroSoundAndUnlockInterface();
	void onIntroSoundPlayed();
	void queueSpellAffectedAnimations(const BattleSpellCast & receipt, const CSpell * spell);
	auto makeShadowGiftEvaluator(BattleID localBattleID, uint32_t targetUnitID, const CSpell * spell);
	auto makePurifyConfirmation(const BattleAction & pending, BattleID localBattleID, const BattleHex & center,
		ObjectInstanceID heroID, uint64_t session);
	auto makeTemporalFieldEvaluator(BattleID localBattleID, const CSpell * spell);
	auto makeTemporalFieldConfirmation(const BattleAction & pending, BattleID localBattleID, const CSpell * spell);

	void installShadowGiftUI();
	void installSelectiveDispelUI();
	void installPurifyUI();
	void installTemporalFieldUI();
public:
	/// Show an authoritative immediate Order continuation through the ordinary chooser.
	/// copy of initial armies (for result window)
	const CCreatureSet *army1;
	const CCreatureSet *army2;

	std::shared_ptr<BattleWindow> windowObject;
	std::shared_ptr<BattleConsole> console;

	/// currently active player interface
	std::shared_ptr<CPlayerInterface> curInt;

	const CGHeroInstance *attackingHeroInstance;
	const CGHeroInstance *defendingHeroInstance;

	ui32 round;

	OverflowSpellPresentation overflowSpellPresentation;
	std::unique_ptr<BattleProjectileController> projectilesController;
	std::unique_ptr<BattleSiegeController> siegeController;
	std::unique_ptr<BattleObstacleController> obstacleController;
	std::unique_ptr<BattleFieldController> fieldController;
	std::unique_ptr<BattleStacksController> stacksController;
	std::unique_ptr<BattleActionsController> actionsController;
	std::unique_ptr<BattleEffectsController> effectsController;

	std::shared_ptr<BattleHero> attackingHero;
	std::shared_ptr<BattleHero> defendingHero;

	bool openingPlaying() const;
	void openingEnd();
	int introSoundChannel = -1; ///< Stopped when the end-with-autocombat key skips the opening.

	bool makingTurn() const;

	BattleID getBattleID() const;
	std::shared_ptr<CPlayerBattleCallback> getBattle() const;

	BattleInterface(const BattleID & battleID, const CCreatureSet *army1, const CCreatureSet *army2, const CGHeroInstance *hero1, const CGHeroInstance *hero2, std::shared_ptr<CPlayerInterface> att, std::shared_ptr<CPlayerInterface> defen, std::shared_ptr<CPlayerInterface> spectatorInt = nullptr);
	~BattleInterface();

	void trySetActivePlayer( PlayerColor player ); // if in hotseat, will activate interface of chosen player
	void activateStack(); //sets activeStack to stackToActivate etc. //FIXME: No, it's not clear at all
	bool requestAutofightingAIToTakeAction();

	void giveCommand(EActionType action, const BattleHex & tile = BattleHex(), SpellID spell = SpellID::NONE);
	void giveCommand(EActionType action, const std::vector<BattleHex> & tiles, SpellID spell = SpellID::NONE);

	void sendCommand(BattleAction command, const CStack * actor = nullptr);

	const CGHeroInstance *getActiveHero(); //returns hero that can currently cast a spell

	void showInterface(Canvas & to);

	void setHeroAnimation(BattleSide side, EHeroAnimType phase);

	void executeSpellCast(); //called when a hero casts a spell

	void appendBattleLog(const std::string & newEntry);

	void redrawBattlefield(); //refresh GUI after changing stack range / grid settings
	CPlayerInterface *getCurrentPlayerInterface() const;

	void tacticNextStack(const CStack *current);
	void tacticPhaseEnd();
	void deploymentPhaseChanged();
	bool isDeploymentPhase() const;

	void setBattleQueueVisibility(bool visible);
	void setStickyHeroWindowsVisibility(bool visible);
	void setStickyQuickSpellWindowVisibility(bool visible);

	void endNetwork();
	void executeStagedAnimations();
	void executeAnimationStage( EAnimationEvents event);
	void onAnimationsStarted();
	void onAnimationsFinished();
	void waitForAnimations();
	bool hasAnimations();
	void checkForAnimations();
	/// true if an action for the given animation stage is still queued (not yet executed)
	bool hasQueuedStage(EAnimationEvents event) const;
	void addToAnimationStage( EAnimationEvents event, const AwaitingAnimationAction & action);

	//call-ins
	void startAction(const BattleAction & action);
	void stackReset(const CStack * stack);
	void stackAdded(const CStack * stack); //new stack appeared on battlefield
	void stackRemoved(uint32_t stackID); //stack disappeared from batlefiled
	void stackActivated(const CStack *stack); //active stack has been changed
	void prepareActivationInput();
	void finishActivationInputPreparation();
	void activeStackReasonChanged(uint32_t stackID, BattleUnitTurnReason reason);
	const newHorizonsQueueActivationStatus::Status & getQueueActivationStatus() const;
	void stackMoved(const CStack *stack, const BattleHexArray & destHex, int distance, bool teleport, BattleDisplacementCause cause); //stack with id number moved to destHex
	void stacksAreAttacked(std::vector<StackAttackedInfo> attackedInfos); //called when a certain amount of stacks has been attacked
	void stackAttacking(const StackAttackInfo & attackInfo); //called when stack with id ID is attacking something on hex dest
	void newRoundFirst();
	void newRound(); //called when round is ended;
	void stackIsCatapulting(const CatapultAttack & ca); //called when a stack is attacking walls
	void battleFinished(const BattleResult& br, QueryID queryID); //called when battle is finished - battleresult window should be printed
	void spellCast(const BattleSpellCast *sc); //called when a hero casts a spell
	void battleStacksEffectsSet(const SetStackEffect & sse); //called when a specific effect is set to stacks
	void castThisSpell(SpellID spellID); //called when player has chosen a spell from spellbook

	void displayBattleLog(const std::vector<MetaString> & battleLog);

	void displaySpellAnimationQueue(const CSpell * spell, const SpellAnimationQueue & q, const BattleHex & destinationTile, bool isHit,
		const AnimationPath & resourceOverride = AnimationPath());
	void displaySpellCast(const CSpell * spell, const BattleHex & destinationTile); //displays spell`s cast animation
	void displaySpellEffect(const CSpell * spell, const BattleHex & destinationTile,
		const AnimationPath & resourceOverride = AnimationPath()); //displays spell`s affected animation
	void displaySpellHit(const CSpell * spell, const BattleHex & destinationTile); //displays spell`s affected animation
	void displaySpellInjury(const CSpell * spell, const BattleHex & destinationTile, bool replayHit);

	void endAction(const BattleAction & action);

	void obstaclePlaced(const std::shared_ptr<const CObstacleInstance> & oi);
	void obstacleRemoved(const ObstacleChanges & obstacle);

	void gateStateChanged(const EGateState state);

	const CGHeroInstance *currentHero() const;
	InfoAboutHero enemyHero() const;

	bool isInTacticsMode();
};
