/*
 * IGameActionCallback.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../battle/HeroCommand.h"
#include "../constants/EntityIdentifiers.h"
#include "../networkPacks/TradeItem.h"
#include "../int3.h"
#include "../mapObjects/GovernorProjectFocus.h"

struct ArtifactLocation;

class JsonNode;
class IShipyard;
class CGHeroInstance;
class CGDwelling;
class CGTownInstance;
class CArmedInstance;
class CGObjectInstance;

enum class EMarketMode : int8_t;
enum class EArmyFormation : int8_t;
namespace newHorizonsGovernors { enum class ProjectType : int8_t; }
namespace newHorizonsElementalNexus { enum class Mode : int8_t; }

class IGameActionCallback
{
public:
	//hero
	virtual void moveHero(const CGHeroInstance *h, const std::vector<int3> & path, bool transit, const EPathfindingLayer & layer) =0; //moves hero alongside provided path
	virtual void moveHero(const CGHeroInstance *h, const int3 & destination, bool transit, const EPathfindingLayer & layer = EPathfindingLayer::AUTO) =0;
	virtual bool dismissHero(const CGHeroInstance * hero)=0; //dismisses given hero; true - successfully, false - not successfully
	virtual void dig(const CGObjectInstance *hero)=0;
	virtual void castSpell(const CGHeroInstance *hero, SpellID spellID, const int3 &pos = int3(-1, -1, -1))=0; //cast adventure map spell

	//town
	virtual void recruitHero(const CGObjectInstance *townOrTavern, const CGHeroInstance *hero, const HeroTypeID & nextHero=HeroTypeID::NONE)=0;
	virtual bool buildBuilding(const CGTownInstance *town, BuildingID buildingID)=0;
	virtual bool visitTownBuilding(const CGTownInstance *town, BuildingID buildingID)=0;
	virtual void recruitCreatures(const CGDwelling *obj, const CArmedInstance * dst, CreatureID ID, ui32 amount,
		si32 level=-1, ObjectInstanceID portalTownId = ObjectInstanceID::NONE)=0;
	/// Requests to link an owned external dwelling to an owned Portal town.
	virtual int selectPortalDwelling(const CGTownInstance * town, ObjectInstanceID source) { return -1; }
	/// Assign, replace, reassign or dismiss (hero == NONE) a remote town steward.
	virtual int assignTownSteward(ObjectInstanceID town, ObjectInstanceID hero) { return -1; }
	/// Commission an additive research project in an owned Governor's Mage Guild.
	virtual int commissionGovernorResearch(ObjectInstanceID town, SpellID spell) { return -1; }
	/// Request a Conflux Elemental Nexus mode change; the server validates ownership and the weekly limit.
	/// Records that this player saw the exact numbers of a neutral army.
	virtual int inspectNeutralArmy(ObjectInstanceID army) { return -1; }
	virtual int changeElementalNexusMode(ObjectInstanceID town, newHorizonsElementalNexus::Mode mode) { return -1; }
	virtual int commissionGovernorProject(ObjectInstanceID town, newHorizonsGovernors::ProjectType type,
		ObjectInstanceID target, SpellID spell = SpellID::NONE, const std::vector<int3> & targetTiles = {},
		newHorizonsGovernors::ProjectFocus focus = newHorizonsGovernors::ProjectFocus::NONE) { return -1; }
	/// Requests one New Horizons Recruitment Muster operation at a town or
	/// eligible external dwelling. The server derives amount/category eligibility
	/// and validates target context and weekly use markers. Optional Broad Muster
	/// parameters request a split between two town rows; the server derives the
	/// second amount from the generated total.
	virtual void musterCreatures(const CGHeroInstance *hero, const CGDwelling *dwelling, CreatureID firstCreature,
		CreatureID secondCreature = CreatureID::NONE, int32_t firstAmount = 0) {}
	virtual void arrangeDemonicReserve(const CGHeroInstance * hero, SlotID activeSlot,
		CreatureID creature, int32_t amount, bool toReserve) {}
	/// Requests that the server unlock the Adventure Spell for this town Guild tier.
	/// The return value only indicates whether the local callback submitted a request.
	virtual bool unlockNewHorizonsAdventureSpell(const CGTownInstance * town, int guildLevel) { return false; }
	virtual bool upgradeCreature(const CArmedInstance *obj, SlotID stackPos, CreatureID newID=CreatureID::NONE)=0; //if newID==-1 then best possible upgrade will be made
	virtual void spellResearch(const CGTownInstance *town, SpellID spellAtSlot, bool accepted)=0;
	virtual void swapGarrisonHero(const CGTownInstance *town)=0;

	virtual void trade(const ObjectInstanceID marketId, EMarketMode mode, TradeItemSell id1, TradeItemBuy id2, ui32 val1, const CGHeroInstance * hero)=0; //mode==0: sell val1 units of id1 resource for id2 resiurce
	virtual void trade(const ObjectInstanceID marketId, EMarketMode mode, const std::vector<TradeItemSell> & id1, const std::vector<TradeItemBuy> & id2, const std::vector<ui32> & val1, const CGHeroInstance * hero)=0;

	/// Answers the open choice of one of the player's heroes; `id` is HeroChoice::id. Possible at any time:
	/// an answer given during the player's battle is kept and applied after it. Returns request ID, or -1.
	virtual int chooseForHero(ObjectInstanceID hero, QueryID id, int option) { return -1; }
	/// The player closed the window without choosing. The choice stays with the hero.
	virtual int postponeHeroChoice(ObjectInstanceID hero, QueryID id) { return -1; }
	/// Returns request ID, or -1 without submission. No cancel/default choice.
	virtual int chooseHeroMastery(ObjectInstanceID hero, QueryID queryID, uint64_t sequence, int choice) { return -1; }
	virtual int chooseCommandEnhancement(ObjectInstanceID hero, QueryID queryID, int64_t milestone, int choice) { return -1; }
	virtual int selectionMade(int selection, QueryID queryID) =0;
	virtual int sendQueryReply(std::optional<int32_t> reply, QueryID queryID) =0;
	virtual int swapCreatures(const CArmedInstance *s1, const CArmedInstance *s2, SlotID p1, SlotID p2)=0;//swaps creatures between two possibly different garrisons // TODO: AI-unsafe code - fix it!
	virtual int mergeStacks(const CArmedInstance *s1, const CArmedInstance *s2, SlotID p1, SlotID p2)=0;//joins first stack to the second (creatures must be same type)
	virtual int mergeOrSwapStacks(const CArmedInstance *s1, const CArmedInstance *s2, SlotID p1, SlotID p2) =0; //first goes to the second
	virtual int splitStack(const CArmedInstance *s1, const CArmedInstance *s2, SlotID p1, SlotID p2, int val)=0;//split creatures from the first stack
	//virtual bool swapArtifacts(const CGHeroInstance * hero1, ui16 pos1, const CGHeroInstance * hero2, ui16 pos2)=0; //swaps artifacts between two given heroes
	virtual bool swapArtifacts(const ArtifactLocation &l1, const ArtifactLocation &l2)=0;
	virtual void scrollBackpackArtifacts(ObjectInstanceID hero, bool left) = 0;
	virtual void sortBackpackArtifactsBySlot(const ObjectInstanceID hero) = 0;
	virtual void sortBackpackArtifactsByCost(const ObjectInstanceID hero) = 0;
	virtual void sortBackpackArtifactsByClass(const ObjectInstanceID hero) = 0;
	virtual void switchHeroOutfit(ObjectInstanceID hero) = 0;
	/// The perk that a worn item shall lend to the hero this week.
	virtual void chooseLentPerk(ObjectInstanceID hero, const std::string & perkId) {}
	virtual void manageHeroCostume(ObjectInstanceID hero, size_t costumeIndex, bool saveCostume) = 0;
	virtual void assembleArtifacts(const ObjectInstanceID & heroID, ArtifactPosition artifactSlot, bool assemble, ArtifactID assembleTo)=0;
	virtual void eraseArtifactByClient(const ArtifactLocation & al)=0;
	virtual bool dismissCreature(const CArmedInstance *obj, SlotID stackPos)=0;
	virtual void saveLocalState(const JsonNode & data)=0;
	virtual void endTurn()=0;
	virtual void buyArtifact(const CGHeroInstance *hero, ArtifactID aid)=0; //used to buy artifacts in towns (including spell book in the guild and war machines in blacksmith)
	virtual void setFormation(const CGHeroInstance * hero, EArmyFormation mode)=0;
	virtual void setTactics(const CGHeroInstance * hero, bool enabled)=0;
	/// The stance in which this hero begins every battle (heroCommands::STANCES).
	virtual void setOpeningStance(const CGHeroInstance * hero, HeroCommand stance) {}
	virtual void setTownName(const CGTownInstance * town, std::string & name)=0;

	virtual void save(const std::string &fname, bool notifySuccess) = 0;
	virtual void sendMessage(const std::string &mess, const CGObjectInstance * currentObject = nullptr) = 0;
	virtual void gamePause(bool pause) = 0;
	virtual void buildBoat(const IShipyard *obj) = 0;
	virtual void requestStatistic() = 0;

	// To implement high-level army management bulk actions
	virtual int bulkMoveArmy(ObjectInstanceID srcArmy, ObjectInstanceID destArmy, SlotID srcSlot) = 0;
	virtual int bulkSplitStack(ObjectInstanceID armyId, SlotID srcSlot, int howMany = 1) = 0;
	virtual int bulkSplitAndRebalanceStack(ObjectInstanceID armyId, SlotID srcSlot) = 0;
	virtual int bulkMergeStacks(ObjectInstanceID armyId, SlotID srcSlot) = 0;


	// Moves all artifacts from one hero to another
	virtual void bulkMoveArtifacts(ObjectInstanceID srcHero, ObjectInstanceID dstHero, bool swap, bool equipped, bool backpack) = 0;
};
