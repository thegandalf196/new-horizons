/*
 * CGameInterface.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "HeroChoicePresentation.h"
#include "../entities/hero/NewHorizonsMasteryRules.h"
#include "../entities/hero/NewHorizonsCommandOffer.h"
#include "../entities/hero/NewHorizonsPerkState.h"
#include "../entities/hero/NewHorizonsFourOfferProgression.h"

#include "CBattleGameInterface.h"
#include "IGameEventsReceiver.h"
#include "../constants/Enumerations.h"

class BattleStateInfoForRetreat;
struct ObjectPosInfo;

class CCallback;
class CCommanderInstance;

using TTeleportExitsList = std::vector<std::pair<ObjectInstanceID, int3>>;
class MetaString;

/// Central class for managing human player / AI interface logic
class DLL_LINKAGE CGameInterface : public CBattleGameInterface, public IGameEventsReceiver
{
public:
	virtual ~CGameInterface() = default;
	virtual void initGameInterface(std::shared_ptr<Environment> ENV, std::shared_ptr<CCallback> CB){};
	virtual void yourTurn(QueryID askID){}; //called AFTER playerStartsTurn(player)

	//pskill is gained primary skill, interface has to choose one of given skills and call callback with selection id
	/// A choice of this hero can be made now. Nothing waits for the answer: the receiver may choose later,
	/// see HeroChoicePresentation. The default asks through the call that belongs to the choice.
	virtual void heroChoicePending(const CGHeroInstance * hero) { presentHeroChoice(*this, *hero); }
	/// The number of pending choices or their state changed.
	virtual void heroChoicesChanged(const CGHeroInstance * hero) {}
	virtual void heroGotMastery(const newHorizonsHeroes::MasteryOffer & offer, QueryID queryID) {}
	virtual void heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer & offer, QueryID queryID) {}
	/// The hero chooses one of its getChampionClassRules(). Answer with chooseForHero and the index; there is no "later".
	virtual void heroGotChampionClass(const CGHeroInstance * hero, QueryID queryID) {}
	virtual void commandProgressionChanged(ObjectInstanceID hero) {}
	virtual void heroGotLevel(const CGHeroInstance *hero, PrimarySkill pskill, std::vector<SecondarySkill> &skills,
		const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID queryID)=0;
	virtual void heroGotLevelWithReroll(const CGHeroInstance * hero, PrimarySkill pskill,
		std::vector<SecondarySkill> & skills, const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks,
		QueryID queryID, bool optionalRerollAvailable, QueryID replacesQueryID, int reachedLevel)
	{
		// Existing AI interfaces keep the ordinary choice path; a refresh belongs
		// only to an interface which explicitly requested the optional reroll.
		if(replacesQueryID < 0)
			heroGotLevel(hero, pskill, skills, perks, queryID);
	}
	virtual void heroGotFourOfferLevel(const CGHeroInstance * hero, PrimarySkill pskill,
		const newHorizonsHeroes::FourOfferProgressionOffer & offers, QueryID queryID,
		bool optionalRerollAvailable, QueryID replacesQueryID, int reachedLevel) = 0;
	virtual void commanderGotLevel (const CCommanderInstance * commander, std::vector<ui32> skills, QueryID queryID)=0;

	// Show a dialog, player must take decision. If selection then he has to choose between one of given components,
	// if cancel he is allowed to not choose. After making choice, CCallback::selectionMade should be called
	// with number of selected component (1 - n) or 0 for cancel (if allowed) and askID.
	virtual void showBlockingDialog(const std::string &text, const std::vector<Component> &components, QueryID askID, const int soundID, bool selection, bool cancel, bool safeToAutoaccept) = 0;

	// all stacks operations between these objects become allowed, interface has to call onEnd when done
	virtual void showGarrisonDialog(const CArmedInstance *up, const CGHeroInstance *down, bool removableUnits, QueryID queryID, const MetaString & customTitle) = 0;
	virtual void showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel, TTeleportExitsList exits, bool impassable, QueryID askID) = 0;
	virtual void showMapObjectSelectDialog(QueryID askID, const Component & icon, const MetaString & title, const MetaString & description, const std::vector<ObjectInstanceID> & objects) = 0;
	virtual void finish(){}; //if for some reason we want to end

	virtual void showWorldViewEx(const std::vector<ObjectPosInfo> & objectPositions, bool showTerrain){};

	virtual std::optional<BattleAction> makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState) = 0;

	/// Invalidates and destroys all paths for all heroes
	virtual void invalidatePaths(){};

	virtual void setColorScheme(ColorScheme scheme){};
	virtual std::string heroRoleDebugText(const CGHeroInstance *) const { return {}; };
};
