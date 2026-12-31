/*
 * CGTownInstance.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "MerchantReservation.h"
#include "../bonuses/BonusSerializationContext.h"

#include "IMarket.h"
#include "CGDwelling.h"
#include "NewHorizonsMagnateIncome.h"
#include "GovernorResearchState.h"
#include "ElementalNexus.h"
#include "../GameConstants.h"
#include <array>
#include "../entities/faction/CFaction.h" // TODO: remove
#include "../entities/faction/CTown.h" // TODO: remove

#include <optional>

class CCastleEvent;
class CTown;
class TownBuildingInstance;
struct TownFortifications;
class TownRewardableBuildingInstance;
struct DamageRange;

template<typename ContainedClass>
class LogicalExpression;

struct DLL_LINKAGE GrowthInfo
{
	struct Entry
	{
		int count;
		std::string description;
		Entry(const std::string &format, int _count);
		Entry(int subID, const BuildingID & building, int _count);
		DLL_LINKAGE Entry(int _count, std::string fullDescription);
	};

	std::vector<Entry> entries;
	int totalGrowth() const;
	int unscaledGrowth() const;
	int handicapPercentage = 100;
	int recruitmentGrowthPercentage = 100;
};

class DLL_LINKAGE CGTownInstance : public CGDwelling, public IShipyard, public IMarket, public INativeTerrainProvider, public ICreatureUpgrader, public scripting::ApiRawPointer<CGTownInstance>
{
public:
	// Disambiguate the scripting tag: CGTownInstance is ApiRawPointer both directly and via CGObjectInstance
	using ScriptingApiName = CGTownInstance;

private:
	friend class CTownInstanceConstructor;
	std::string nameTextId; // identifier of town name, registered in the map text container
	std::string specializationId; // Stable definition ID, independent of the town owner.
	int32_t specializationVisitLastWeek = -1; // Weekly visit specialization (Veterans' Hall) week index.

	std::map<BuildingID, TownRewardableBuildingInstance*> convertOldBuildings(std::vector<TownRewardableBuildingInstance*> oldVector);
	std::set<BuildingID> builtBuildings;

	ObjectInstanceID garrisonHero;
	ObjectInstanceID visitingHero;
public:
	enum EFortLevel {NONE = 0, FORT = 1, CITADEL = 2, CASTLE = 3};
	struct WarMachineShopOffer
	{
		ArtifactID artifact = ArtifactID::NONE;
		si32 price = 0;
	};

	CBonusSystemNode townAndVis;
	si32 built; //how many buildings have been built this turn
	si32 destroyed; //how many buildings have been destroyed this turn
	ui32 identifier; //special identifier from h3m (only > RoE maps)
	PlayerColor alignmentToPlayer; // if set to non-neutral, random town will have same faction as specified player
	std::set<BuildingID> forbiddenBuildings;
	std::map<BuildingID, std::unique_ptr<TownRewardableBuildingInstance>> rewardableBuildings;
	std::vector<SpellID> possibleSpells, obligatorySpells;
	std::vector<std::vector<SpellID> > spells; //spells[level] -> vector of spells, first will be available in guild
	/// Actual visible fixed-school spell count per level. Fixed-school generation
	/// stores no hidden replacement reserve. Empty preserves historical rules.
	std::vector<si32> newHorizonsMageGuildVisibleSpells;
	/// Required school assigned to each visible fixed-school spell. Retained in
	/// serialized town state so the generated Guild remains deterministic.
	std::vector<std::vector<SpellSchool>> newHorizonsMageGuildVisibleSpellSchools;
	/// Additional publicly visible spells, appended after the ordinary prefix.
	std::array<std::vector<SpellID>, GameConstants::SPELL_LEVELS> newHorizonsSageRevealedSpells;
	newHorizonsGovernors::ResearchState governorResearch;
	void validateNewHorizonsSageSerialization() const;
	void revealNewHorizonsSageSpell(int level, SpellID spell);
	std::vector<CCastleEvent> events;
	std::pair<si32, si32> bonusValue;//var to store town bonuses (rampart = resources from mystic pond, factory = save debts);
	int32_t spellResearchCounterDay;
	int32_t spellResearchAcceptedCounter;
	std::vector<si32> spellResearchPendingRerollsCounters;
	bool spellResearchAllowed;
	/// New Horizons' most recent weekly Mystic Pond picks, kept on the town so
	/// the result remains visible after the week-start packet and after saves.
	std::vector<GameResID> newHorizonsMysticPondResources;
	newHorizonsEconomy::MagnateIncome newHorizonsMagnateIncome;
	/// House of Wisdom storefront.  The generated stock belongs to the town,
	/// rather than to a client window, so purchases and saves remain
	/// authoritative and deterministic.
	std::vector<SpellID> newHorizonsHouseOfWisdomScrolls;
	bool newHorizonsHouseOfWisdomInitialized = false;
	/// Calendar month whose start produced the current stock (1 for the initial stock);
	/// 0 in an older save, whose first refresh is at the next month start.
	int32_t newHorizonsHouseOfWisdomRefreshMonth = 0;
	MerchantReservation merchantReservation;
	/// Guild tiers whose canonical New Horizons Adventure Spell has been
	/// permanently unlocked for this town.
	std::set<si32> newHorizonsAdventureSpellGuildLevelsUnlocked;
	/// Retired Portal of Summoning source link and its weekly selection counters.
	/// Still serialized so older saves load; the Portal now teleports and these have no effect.
	ObjectInstanceID portalSourceDwellingId = ObjectInstanceID::NONE;
	int32_t portalLastSelectionWeek = -1;
	int32_t portalSelectionsThisWeek = 0;
	/// Conflux Elemental Nexus growth mode and the week it last changed.
	newHorizonsElementalNexus::State elementalNexus;
	void validateTownBonusSerialization(BonusSerializationContext context) const;

	/// Map author supplied the initial army, including an explicitly empty army.
	bool customInitialGarrison = false;

	//////////////////////////////////////////////////////////////////////////
	template <typename Handler> void serialize(Handler &h)
	{
		if(h.saving)
			validateTownBonusSerialization(BonusSerializationContext::fromHandler(h));
		if(h.saving)
			newHorizonsMagnateIncome.validate();
		if(h.saving)
			validateNewHorizonsSageSerialization();
		if(h.saving)
			governorResearch.validateSerialization(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH));
		if(h.saving && ((portalSourceDwellingId == ObjectInstanceID::NONE && portalLastSelectionWeek != -1)
			|| (portalSourceDwellingId != ObjectInstanceID::NONE && portalLastSelectionWeek < 0)))
			throw std::runtime_error("Invalid New Horizons Portal source state");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_PORTAL_SOURCE)
			&& (portalSourceDwellingId != ObjectInstanceID::NONE || portalLastSelectionWeek != -1))
			throw std::runtime_error("New Horizons Portal source requires the new save format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS)
			&& portalSelectionsThisWeek > 1)
			throw std::runtime_error("Multiple Portal selections require Governor project tracks");
		if(h.saving && (portalSelectionsThisWeek < 0 || portalSelectionsThisWeek > 6
			|| (portalLastSelectionWeek < 0 && portalSelectionsThisWeek != 0)
			|| (portalLastSelectionWeek >= 0 && portalSelectionsThisWeek == 0)))
			throw std::runtime_error("Invalid New Horizons Portal weekly selection count");

		h & static_cast<CGDwelling&>(*this);
		h & nameTextId;
		if(!h.hasFeature(Handler::Version::TOWN_NAME_TEXT_ID))
		{
			// pre-migration saves stored the player's rename as free-form text;
			// CGameState::updateOnLoad registers it and drops it
			h & legacyCustomName;
		}
		h & built;
		h & destroyed;
		h & identifier;

		h & garrisonHero;
		h & visitingHero;

		h & alignmentToPlayer;
		h & forbiddenBuildings;
		h & builtBuildings;
		h & bonusValue;
		h & possibleSpells;
		h & obligatorySpells;
		h & spells;
		h & events;
		h & spellResearchCounterDay;
		h & spellResearchAcceptedCounter;
		h & spellResearchAllowed;
		h & rewardableBuildings;
		h & townAndVis;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_RESEARCH))
			h & governorResearch;
		else if(!h.saving)
			governorResearch = {};

		if(h.hasFeature(Handler::Version::SPELL_RESEARCH_IMPROVEMENTS))
			h & spellResearchPendingRerollsCounters;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_PORTAL_SOURCE))
		{
			h & portalSourceDwellingId;
			h & portalLastSelectionWeek;
		}
		else if(!h.saving)
		{
			portalSourceDwellingId = ObjectInstanceID::NONE;
			portalLastSelectionWeek = -1;
		}
		if((portalSourceDwellingId == ObjectInstanceID::NONE && portalLastSelectionWeek != -1)
			|| (portalSourceDwellingId != ObjectInstanceID::NONE && portalLastSelectionWeek < 0))
			throw std::runtime_error("Invalid New Horizons Portal source state");
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS))
			h & portalSelectionsThisWeek;
		else if(!h.saving)
			portalSelectionsThisWeek = portalLastSelectionWeek < 0 ? 0 : 1;
		if(portalSelectionsThisWeek < 0 || portalSelectionsThisWeek > 6
			|| (portalLastSelectionWeek < 0 && portalSelectionsThisWeek != 0)
			|| (portalLastSelectionWeek >= 0 && portalSelectionsThisWeek == 0))
			throw std::runtime_error("Invalid New Horizons Portal weekly selection count");

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_MAGE_GUILD_SLOTS))
		{
			h & newHorizonsMageGuildVisibleSpells;
			h & newHorizonsMageGuildVisibleSpellSchools;
		}
		else if(h.saving && (!newHorizonsMageGuildVisibleSpells.empty()
			|| !newHorizonsMageGuildVisibleSpellSchools.empty()))
			throw std::runtime_error("Cannot discard New Horizons Mage Guild slot counts");
		else if(!h.saving)
		{
			newHorizonsMageGuildVisibleSpells.clear();
			newHorizonsMageGuildVisibleSpellSchools.clear();
		}

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_SAGE_GUILD_VISITS))
			h & newHorizonsSageRevealedSpells;
		else if(!h.saving)
			newHorizonsSageRevealedSpells = {};
		if(!h.saving)
			validateNewHorizonsSageSerialization();

		if(h.hasFeature(Handler::Version::TOWN_CUSTOM_INITIAL_GARRISON))
			h & customInitialGarrison;
		else if(!h.saving)
			customInitialGarrison = false;

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_MYSTIC_POND_RESULTS))
			h & newHorizonsMysticPondResources;
		else if(h.saving && !newHorizonsMysticPondResources.empty())
			throw std::runtime_error("Cannot discard New Horizons Mystic Pond result");
		else if(!h.saving)
			newHorizonsMysticPondResources.clear();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_HOUSE_OF_WISDOM))
		{
			h & newHorizonsHouseOfWisdomScrolls;
			h & newHorizonsHouseOfWisdomInitialized;
		}
		else if(h.saving && (newHorizonsHouseOfWisdomInitialized || !newHorizonsHouseOfWisdomScrolls.empty()))
			throw std::runtime_error("Cannot discard New Horizons House of Wisdom stock");
		else if(!h.saving)
		{
			newHorizonsHouseOfWisdomScrolls.clear();
			newHorizonsHouseOfWisdomInitialized = false;
		}

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_ADVENTURE_SPELL_UNLOCKS))
			h & newHorizonsAdventureSpellGuildLevelsUnlocked;
		else if(h.saving && !newHorizonsAdventureSpellGuildLevelsUnlocked.empty())
			throw std::runtime_error("Cannot discard New Horizons Adventure Spell unlocks");
		else if(!h.saving)
			newHorizonsAdventureSpellGuildLevelsUnlocked.clear();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_MAGNATE))
			h & newHorizonsMagnateIncome;
		else if(!h.saving)
			newHorizonsMagnateIncome = {};

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_SPECIALIZATIONS))
			h & specializationId;
		else if(h.saving && !specializationId.empty())
			throw std::runtime_error("Town specializations require save format 1186");
		else if(!h.saving)
			specializationId.clear();

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_ELEMENTAL_NEXUS))
			h & elementalNexus;
		else if(h.saving && !elementalNexus.isDefault())
			throw std::runtime_error("The Elemental Nexus mode requires the Elemental Nexus save format");
		else if(!h.saving)
			elementalNexus = {};

		// Dropping the month for an older format loses nothing: refreshes only happen on a
		// month's first day, so an unknown month still refreshes at the next month start.
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_HOUSE_OF_WISDOM_REFRESH))
			h & newHorizonsHouseOfWisdomRefreshMonth;
		else if(!h.saving)
			newHorizonsHouseOfWisdomRefreshMonth = 0;

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS))
			h & specializationVisitLastWeek;
		else if(h.saving && specializationVisitLastWeek != -1)
			throw std::runtime_error("Town specialization weekly visit state requires save format 1204");
		else if(!h.saving)
			specializationVisitLastWeek = -1;

		if(h.hasFeature(Handler::Version::NEW_HORIZONS_MERCHANT_RESERVATIONS))
			h & merchantReservation;
		else if(!h.saving)
			merchantReservation = {};

		if(!h.saving)
			for(const auto guildLevel : newHorizonsAdventureSpellGuildLevelsUnlocked)
				if(guildLevel < 1 || guildLevel > 5)
					throw std::runtime_error("Invalid New Horizons Adventure Spell Guild tier in town state");

		if(!h.saving)
		{
			postDeserialize();

			//older towns lack retreat permission bonuses or still carry the Escape Tunnel's retreat instead of sorties
			if(!h.hasFeature(Handler::Version::NEW_HORIZONS_SECRET_TUNNEL) && getFactionID().hasValue())
				recreateBuildingsBonuses();
		}
	}
	//////////////////////////////////////////////////////////////////////////

	CBonusSystemNode & whatShouldBeAttached() override;
	std::string nodeName() const override;
	void updateMoraleBonusFromArmy() override;
	void postDeserialize();
	void recreateBuildingsBonuses();
	void setVisitingHero(CGHeroInstance *h);
	void setGarrisonedHero(CGHeroInstance *h);
	const CArmedInstance *getUpperArmy() const; //garrisoned hero if present or the town itself
	/// Only for a copy that stands for a town out of sight: nobody knows who is in it now. The troops of a hero in
	/// the original's garrison stay with the copy as its own.
	void forgetHeroes(const CGTownInstance & original);
	const CGHeroInstance * getVisitingHero() const;
	const CGHeroInstance * getGarrisonHero() const;

	std::string getNameTextID() const;

	/// Only set when loading a pre-TOWN_NAME_TEXT_ID save, consumed by CGameState::updateOnLoad
	std::string legacyCustomName;
	void setNameTextId(const std::string & newName);
	const std::string & getSpecializationId() const { return specializationId; }
	/// Used by authored map setup and the random map generator.
	void setSpecializationId(std::string id) { specializationId = std::move(id); }
	int32_t getSpecializationVisitLastWeek() const { return specializationVisitLastWeek; }
	void setSpecializationVisitLastWeek(int32_t week) { specializationVisitLastWeek = week; }
	/// Registers the player-chosen name in the map text container and points this town at it
	void setCustomName(CMap & map, const std::string & newName);

	//////////////////////////////////////////////////////////////////////////

	bool passableFor(PlayerColor color) const override;
	//int3 getSightCenter() const override; //"center" tile from which the sight distance is calculated
	int getSightRadius() const override; //returns sight distance
	BoatId getBoatType() const override; //0 - evil (if a ship can be evil...?), 1 - good, 2 - neutral
	EPathfindingLayer getBoatLayer() const override;
	void getOutOffsets(std::vector<int3> &offsets) const override; //offsets to obj pos when we boat can be placed. Parameter will be cleared
	EGeneratorState shipyardStatus() const override;
	const IObjectInterface * getObject() const override;
	int getMarketEfficiency() const override; //=market count
	double getResourceExchangeEffectiveness(GameResID resourceToSell, GameResID resourceToBuy) const override;
	std::set<EMarketMode> availableModes() const override;
	std::vector<TradeItemBuy> availableItemsIds(EMarketMode mode) const override;
	const std::vector<SpellID> & getHouseOfWisdomScrolls() const;
	void initializeHouseOfWisdomScrolls(IGameRandomizer & gameRandomizer);
	/// A refresh passes its calendar month; other stock changes keep the recorded month.
	void setHouseOfWisdomScrolls(std::vector<SpellID> scrolls, std::optional<int32_t> refreshMonth = std::nullopt);
	int32_t getHouseOfWisdomRefreshMonth() const { return newHorizonsHouseOfWisdomRefreshMonth; }
	/// Server only: on a month's first day, six new distinct eligible scrolls replace the stock.
	void refreshHouseOfWisdomScrolls(IGameEventCallback & gameEvents, IGameRandomizer & gameRandomizer) const;
	/// The slot that the Artifact Merchant keeps this week for a combination artifact of the kingdom.
	const MerchantReservation & getMerchantReservation() const { return merchantReservation; }
	void setMerchantReservation(const MerchantReservation & value) { merchantReservation = value; }
	ObjectInstanceID getObjInstanceID() const override;
	void updateAppearance();

	//////////////////////////////////////////////////////////////////////////

	bool needsLastStack() const override;
	CGTownInstance::EFortLevel fortLevel() const;
	TownFortifications fortificationsLevel() const;
	int hallLevel() const; // -1 - none, 0 - village, 1 - town, 2 - city, 3 - capitol
	int mageGuildLevel() const; // -1 - none, 0 - village, 1 - town, 2 - city, 3 - capitol
	bool hasNewHorizonsAdventureSpellUnlocked(int guildLevel) const;
	void setNewHorizonsAdventureSpellUnlocked(int guildLevel);
	int getHordeLevel(const int & HID) const; //HID - 0 or 1; returns creature level or -1 if that horde structure is not present
	int creatureGrowth(const int & level) const;
	int creatureBaseGrowth(CreatureID creature) const;
	int creatureHordeGrowth(CreatureID creature) const;
	/// Fixed building contribution before Grail and handicap modifiers; independent of build state.
	int creatureBuildingGrowth(BuildingID building, CreatureID creature) const;
	GrowthInfo getGrowthInfo(int level) const;
	bool hasFort() const;
	bool hasCapitol() const;
	bool hasBuiltResourceMarketplace() const;
	//checks if special building with type buildingID is constructed
	bool hasBuilt(BuildingSubID::EBuildingSubID buildingID) const;
	//checks if building is constructed and town has same subID
	bool hasBuilt(const BuildingID & buildingID) const;
	void addBuilding(const BuildingID & buildingID);
	void removeBuilding(const BuildingID & buildingID);
	void removeAllBuildings();
	std::set<BuildingID> getBuildings() const;

	ResourceSet getBuildingCost(const BuildingID & buildingID) const;
	/// Current resident projection, sampled by NewTurn at the day boundary.
	/// Included in dailyIncome; this subtotal precedes the ordinary handicap.
	/// `excluded` leaves out that hero's own steward Gold (Jenova's Patroness).
	int32_t getStewardGoldBeforeHandicap(const CGHeroInstance * excluded = nullptr) const;
	ResourceSet dailyIncome() const override;
	const newHorizonsEconomy::MagnateIncome & getNewHorizonsMagnateIncome() const { return newHorizonsMagnateIncome; }
	void setNewHorizonsMagnateIncome(const newHorizonsEconomy::MagnateIncome & snapshot)
	{
		snapshot.validate();
		newHorizonsMagnateIncome = snapshot;
	}
	std::vector<CreatureID> providedCreatures() const override;

	int spellsAtLevel(int level, bool checkGuild) const; //levels are counted from 1 (1 - 5)
	/// Legacy Spell Research helper. Returns the reserve index offered for a
	/// visible spell slot, or -1 when the slot/candidate is invalid. Fixed-school
	/// New Horizons Guilds reject research before reaching this path.
	int spellResearchCandidateIndex(int level, int visibleIndex) const;
	bool armedGarrison() const; //true if town has creatures in garrison or garrisoned hero
	int getTownLevel() const;

	LogicalExpression<BuildingID> genBuildingRequirements(const BuildingID & build, bool deep = false) const;

	void mergeGarrisonOnSiege(IGameEventCallback & gameEvents) const; // merge garrison into army of visiting hero
	void removeCapitols(IGameEventCallback & gameEvents, const PlayerColor & owner) const;
	void clearArmy(IGameEventCallback & gameEvents) const;
	void addHeroToStructureVisitors(IGameEventCallback & gameEvents, const CGHeroInstance *h, si64 structureInstanceID) const; //hero must be visiting or garrisoned in town
	void deleteTownBonus(BuildingID bid);

	const CTown * getTown() const;
	const CFaction * getFaction() const;

	/// INativeTerrainProvider
	FactionID getFactionID() const override;
	bool isNativeTerrain(TerrainId terrain) const override;
	TerrainId getBattleTerrain() const override;

	/// Returns ID of war machine that is produced by specified building or NONE if this is not built or if building does not produce war machines
	ArtifactID getWarMachineInBuilding(BuildingID) const;
	/// Returns true if provided war machine is available in any of built buildings of this town
	bool isWarMachineAvailable(ArtifactID) const;
	/// Returns the saved-rules shop inventory for built machine-selling buildings, deduplicated by artifact.
	std::vector<WarMachineShopOffer> getWarMachineShopOffers() const;
	/// Returns the New Horizons v3 base output for a town's defensive towers, or empty for legacy rules.
	std::optional<int> getNewHorizonsDefensiveTowerBaseDamage() const;

	CGTownInstance(IGameInfoCallback *cb);
	virtual ~CGTownInstance();

	///IObjectInterface overrides
	void newTurn(IGameEventCallback & gameEvents, IGameRandomizer & gameRandomizer) const override;
	void onHeroVisit(IGameEventCallback & gameEvents, const CGHeroInstance * h) const override;
	void onHeroLeave(IGameEventCallback & gameEvents, const CGHeroInstance * h) const override;
	void blockingDialogAnswered(IGameEventCallback & gameEvents, const CGHeroInstance * hero, int32_t answer) const override;
	void initObj(IGameRandomizer & gameRandomizer) override;
	void pickRandomObject(IGameRandomizer & gameRandomizer) override;
	void battleFinished(IGameEventCallback & gameEvents, const CGHeroInstance * hero, const BattleResult & result) const override;
	MetaString getObjectName() const override;

	void fillUpgradeInfo(UpgradeInfo & info, const CStackInstance &stack) const override;

	void afterAddToMap(CMap * map) override;
	void afterRemoveFromMap(CMap * map) override;

	inline bool isBattleOutsideTown(const CGHeroInstance * defendingHero) const
	{
		return defendingHero && getGarrisonHero() && defendingHero != getGarrisonHero();
	}
protected:
	void setPropertyDer(ObjProperty what, ObjPropertyID identifier) override;
	void serializeJsonOptions(JsonSerializeFormat & handler) override;

private:
	FactionID randomizeFaction(vstd::RNG & rand);
	void setOwner(IGameEventCallback & gameEvents, const PlayerColor & owner) const;
	void onTownCaptured(IGameEventCallback & gameEvents, const PlayerColor & winner) const;
	int getDwellingBonus(const std::vector<CreatureID>& creatureIds, const std::vector<const CGObjectInstance* >& dwellings) const;
	bool townEnvisagesBuilding(BuildingSubID::EBuildingSubID bid) const;
	void serializeJsonBuildings(JsonSerializeFormat & handler);
	void initializeConfigurableBuildings(IGameRandomizer & gameRandomizer);
	void initializeNeutralTownGarrison(vstd::RNG & rand);
};

namespace newHorizonsTownGate
{
/// New Horizons: the Castle Gate teleport is Dungeon's Portal of Summoning and connects only Dungeon towns.
inline bool connects(const CGTownInstance & town)
{ return town.getFactionID() == FactionID::DUNGEON && town.hasBuilt(BuildingSubID::CASTLE_GATE); }
}
