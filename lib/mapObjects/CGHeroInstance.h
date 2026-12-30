/*
 * CGHeroInstance.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../bonuses/BonusSerializationContext.h"

#include "ItemDay.h"
#include "../entities/artifact/HeroOutfits.h"
#include "../entities/hero/HeroChoices.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../pathfinder/NewHorizonsLighthouse.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include "../entities/hero/NewHorizonsCommandState.h"
#include "../entities/hero/NewHorizonsCommandPlacement.h"
#include "../entities/hero/NewHorizonsMasteryState.h"
#include "../entities/hero/NewHorizonsPerkState.h"
#include "EstatesArtifactQuote.h"
#include "../nativeRules/PreparedPilotRules.h"
#include "../nativeRules/CapturedRuleEnvelope.h"
#include "../entities/hero/NewHorizonsNecromancyPolicy.h"
#include "../entities/hero/SpellPointState.h"
#include "../spells/NewHorizonsMagic.h"
#include "../serializer/WorldWriteChecks.h"

#include <vcmi/spells/Caster.h>

#include "IOwnableObject.h"

#include "army/CArmedInstance.h"
#include "army/CCommanderInstance.h"

#include "../bonuses/BonusCache.h"
#include "../entities/hero/EHeroGender.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

class CHero;
class CGBoat;
class CGTownInstance;
class CMap;
class UpgradeInfo;
class TurnInfo;

struct TerrainTile;
struct TurnInfoCache;
enum class HeroCommand : int8_t;

class DLL_LINKAGE CGHeroPlaceholder : public CGObjectInstance
{
public:
	using CGObjectInstance::CGObjectInstance;

	/// if this is placeholder by power, then power rank of desired hero
	std::optional<ui8> powerRank;

	/// if this is placeholder by type, then hero type of desired hero
	std::optional<HeroTypeID> heroType;

	template <typename Handler> void serialize(Handler &h)
	{
		h & static_cast<CGObjectInstance&>(*this);
		h & powerRank;
		h & heroType;
	}
	
protected:
	void serializeJsonOptions(JsonSerializeFormat & handler) override;
};


class DLL_LINKAGE CGHeroInstance : public CArmedInstance, public IBoatGenerator, public CArtifactSet, public spells::Caster, public AFactionMember, public ICreatureUpgrader, public IOwnableObject, public scripting::ApiRawPointer<CGHeroInstance>
{
	friend class caravans::PreparedCaravanArmy;
public:
	// Disambiguate the scripting tag: CGHeroInstance is ApiRawPointer both directly and via CGObjectInstance
	using ScriptingApiName = CGHeroInstance;

private:
	EPathfindingLayer protectedAdventureFlightLayer = EPathfindingLayer::LAND;
	// We serialize heroes into JSON for crossover
	friend class CampaignState;
	friend class CMapLoaderH3M;
	friend class CMapFormatJson;

	PrimarySkillsCache primarySkills;
	MagicSchoolMasteryCache magicSchoolMastery;
	BonusValueCache manaPerKnowledgeCached;
	newHorizonsHeroes::SpellPointState spellPointState;
	bool spellPointsInitialized = false;
	// Derived reconciliation cache; never serialized. Bonus-tree changes invalidate it.
	std::optional<int32_t> spellPointCapacityRevision;
	std::unique_ptr<TurnInfoCache> turnInfoCache;
	std::unique_ptr<CCommanderInstance> commander;

	std::set<SpellID> spells; //known spells (spell IDs)
	ObjectInstanceID visitedTown; //set if hero is visiting town or in the town garrison
	ObjectInstanceID boardedBoat; //set to CGBoat when sailing

	ui32 movement; //remaining movement points
	bool inTownGarrison; // if hero is in town garrison

	std::pair<int32_t, int32_t> getMoraleLimits() const override;
	TConstBonusListPtr getMoraleBonuses() const override;
	bool isSpellbinderHatGrantEligible(const SpellID & spell) const;
	void refreshCreatureLineSpecialtyBonuses(bool createIfMissing);
	void refreshFortuneChildSpecialtyBonus();
	bool canLearnSpellImpl(const spells::Spell * spell, bool allowBanned,
		bool ignoreSchoolProficiency, bool logWarnings, bool allowAdventureGuildUnlock) const;

public:
	IGameInfoCallback * getCallback() const final { return cb; }
	CreatureID getCreatureLineSpecialtyTarget() const;
	void validateHeroBonusSerialization(BonusSerializationContext context) const;

	void validateDefaultCreatureLineSerialization() const;
	//////////////////////////////////////////////////////////////////////////
	//format:   123
	//          8 4
	//          765
	ui8 moveDir;
	bool tacticFormationEnabled;
	/// The stance in which this hero begins every battle; the computer chooses its own for each battle.
	HeroCommand openingStance;

	//////////////////////////////////////////////////////////////////////////

	TExpType exp; //experience points
	ui32 level; //current level of hero

	/// If not NONE - then hero should use portrait from referenced hero type
	HeroTypeID customPortraitSource;
	std::vector<std::pair<SecondarySkill,ui8> > secSkills; //first - ID of skill, second - level of skill (1 - basic, 2 - adv., 3 - expert); if hero has ability (-1, -1) it meansthat it should have default secondary abilities
	EHeroGender gender;

	std::string nameCustomTextId;
	std::string biographyCustomTextId;

	static constexpr si32 UNINITIALIZED_MANA = -1;
	static constexpr ui32 UNINITIALIZED_MOVEMENT = -1;
	static constexpr auto UNINITIALIZED_EXPERIENCE = std::numeric_limits<TExpType>::max();
	static const ui32 NO_PATROLLING;

	std::set<ObjectInstanceID> visitedObjects;

	struct DLL_LINKAGE Patrol
	{
		bool patrolling{false};
		int3 initialPos;
		ui32 patrolRadius{NO_PATROLLING};
		template <typename Handler> void serialize(Handler &h)
		{
			h & patrolling;
			h & initialPos;
			h & patrolRadius;
		}
	} patrol;

	inline bool isInitialized() const
	{ // has this hero been on the map at least once?
		return movement != UNINITIALIZED_MOVEMENT && spellPointsInitialized;
	}

	/// Buffer-inclusive spendable Spell Points. Buffer is included exactly once.
	int64_t getManaAvailable() const;
	int32_t getNormalSpellPoints() const;
	int32_t getBufferSpellPoints() const;
	bool areSpellPointsInitialized() const { return spellPointsInitialized; }
	/// Initialize or restore an exact saved pool pair. Invalid negative values are rejected.
	void initializeSpellPoints(int32_t normal, int32_t buffer = 0);
	void restoreSpellPointSnapshot(int32_t normal, int32_t buffer);
	void setNormalSpellPoints(int32_t value);
	bool restoreNormalSpellPoints(int32_t amount);
	bool grantBufferSpellPoints(int32_t amount);
	bool removeBufferSpellPoints(int64_t amount);
	bool spendSpellPoints(int64_t amount);
	/// Clamp Normal after capacity-affecting changes; inactive legacy rules stay uncapped.
	void clampSpellPointsToCapacity();

	//int3 getSightCenter() const; //"center" tile from which the sight distance is calculated
	int getSightRadius() const override; //sight distance (should be used if player-owned structure)
	//////////////////////////////////////////////////////////////////////////

	BoatId getBoatType() const override; //0 - evil (if a ship can be evil...?), 1 - good, 2 - neutral
	EPathfindingLayer getBoatLayer() const override;
	void getOutOffsets(std::vector<int3> &offsets) const override; //offsets to obj pos when we boat can be placed
	const IObjectInterface * getObject() const override;

	//////////////////////////////////////////////////////////////////////////

	// no *Translated() accessors: a map may rename this hero, so its name lives in a
	// map overlay that only the rendering side can resolve
	std::string getBiographyTextID() const;

	std::string getNameTextID() const;

	HeroTypeID getPortraitSource() const;
	int32_t getIconIndex() const;

	/// The champion class once chosen, otherwise the base class. Rules follow the base class alone, see getHeroClass.
	std::string getClassNameTextID() const;
	std::string getBaseClassNameTextID() const;

	bool inBoat() const;
	CGBoat * getBoat();
	const CGBoat * getBoat() const;
	void setBoat(CGBoat * getBoat);

	/// Returns ID of existing war machine that will be replaced if hero were to purchase new war machine
	/// If there is no replaced war machine (for example slot is empty), method will return empty ArtifactID
	ArtifactID getReplacedWarMachine(ArtifactID newWarMachine) const;
	bool hasSpellbook() const;
	int maxSpellLevel() const;
	void addSpellToSpellbook(const SpellID & spell);
	void removeSpellFromSpellbook(const SpellID & spell);
	/// True for durable knowledge, eligible temporary inscriptions, or an active
	/// perk-granted variant. Variant grants still require a physical Spellbook.
	bool isSpellInscribedForCasting(const SpellID & spell) const;
	/// Durable entries plus eligible temporary or perk-granted entries for casting consumers.
	std::set<SpellID> getInscribedSpellsForCasting() const;
	bool spellbookContainsSpell(const SpellID & spell) const;
	std::vector<BonusSourceID> getSourcesForSpell(const SpellID & spell) const;
	void removeSpellbook();
	void removeAllSpells();
	/// Durable spellbook entries plus active perk-granted variants. This is a
	/// derived view; only the underlying `spells` set is serialized.
	std::set<SpellID> getSpellsInSpellbook() const;
	EAlignment getAlignment() const;
	bool needsLastStack()const override;

	ResourceSet dailyIncome() const override;

	std::vector<CreatureID> providedCreatures() const override;
	const IOwnableObject * asOwnable() const final;

	//INativeTerrainProvider
	FactionID getFactionID() const override;
	bool isNativeTerrain(TerrainId terrain) const override;
	/// Whether this hero uses the saved New Horizons adventure-movement rules.
	/// Legacy heroes intentionally retain the ordinary speed/terrain path.
	bool usesNewHorizonsMovement() const;
	/// Identifies the two artifact movement bonuses replaced by paid Adventure
	/// Spell grants in the current saved New Horizons magic rules.
	bool isNewHorizonsAdventureMovementArtifactBonus(const Bonus & bonus) const;
	/// New Horizons movement affinity is granted by the hero's faction (or an
	/// explicit native-terrain bonus) or by an army whose every roster stack is
	/// native to the terrain.  This is separate from legacy battle affinity.
	bool hasNewHorizonsTerrainAffinity(TerrainId terrain,
		const CCreatureSet * projectedArmy = nullptr) const;
	int getLowestCreatureSpeed() const;
	/// With completedDay, what a specialty adds at the end of a whole day counts too.
	si32 manaRegain(bool completedDay = false) const; //how many points of mana can hero regain "naturally" in one day
	/// Calculate next-day mana, optionally using the Movement limit captured before pool bonus expiry.
	si32 getManaNewTurn(bool completedDay = true, std::optional<int> previousMovementLimit = std::nullopt) const;
	int getCurrentLuck(int stack=-1, bool town=false) const;
	const JsonNode & getMagicRules() const;
	EPathfindingLayer getProtectedAdventureFlightLayer() const { return protectedAdventureFlightLayer; }
	void setProtectedAdventureFlightLayer(EPathfindingLayer layer);
	void validateProtectedAdventureMobilitySerialization() const;
	std::vector<SpellSchool> getSpellSchools(const spells::Spell * spell) const;
	int getSpellLevel(const spells::Spell * spell) const;
	int32_t getListedSpellCost(const spells::Spell * sp) const;
	int32_t getSpellCost(const spells::Spell * sp) const; //do not use during battles -> bonuses from army would be ignored

	/// School insufficiency is reported only when it is the sole failed learning gate.
	enum class SpellLearningStatus
	{
		LEARNABLE,
		INSUFFICIENT_SCHOOL,
		UNAVAILABLE
	};

	SpellLearningStatus getSpellLearningStatus(const spells::Spell * spell, bool allowBanned = false) const;
	bool canLearnSpell(const spells::Spell * spell, bool allowBanned = false) const;
	/// Shared acquisition eligibility for an accepted newly received scroll.
	bool canLearnSpellFromAcquiredScroll(SpellID spell) const;
	/// Paid Adventure spells may only be taught by an owned, unlocked Guild being visited.
	bool canLearnAdventureSpellFromGuild(const spells::Spell * spell, const CGTownInstance * town) const;
	bool canCastThisSpell(const spells::Spell * spell) const; //determines if this hero can cast given spell; takes into account existing spell in spellbook, existing spellbook and artifact bonuses

	/// convert given position between map position (CGObjectInstance::pos) and visitable position used for hero interactions
	int3 convertToVisitablePos(const int3 & position) const;
	int3 convertFromVisitablePos(const int3 & position) const;

	// ----- primary and secondary skill, experience, level handling -----

	/// Returns true if hero has lower level than should upon his experience.
	bool gainsLevel() const;

	ui8 getSecSkillLevel(const SecondarySkill & skill) const; //0 - no skill
	int getPrimSkillLevel(PrimarySkill id) const;
	/// Resolve permanent derived stats against the caller's projection of all four primaries.
	int getProjectedPrimSkillLevel(PrimarySkill id, const BonusList & primary) const;
	bool usesPrimaryGrowth() const;
	std::optional<newHorizonsHeroes::PrimaryGrowthView> getPrimaryGrowthView() const;
	const JsonNode & getPrimaryGrowthRules() const { return primaryGrowthRules; }
	/// Validated capture/import replacement; publishes immutable rules and native
	/// projections together. Existing acquired ranks/perks are preserved.
	void replaceCapturedPrimaryGrowthRules(JsonNode rules);
	/// Load-time Quartermaster roster upgrade of a Beta 12 capture: binds the
	/// already validated documents, the migrated selections and the needed rank (null growth keeps it).
	void adoptQuartermasterMigration(std::shared_ptr<const nativeRules::CapturedRuleDocument> perks,
		std::shared_ptr<const nativeRules::CapturedRuleDocument> growth,
		std::vector<newHorizonsHeroes::PerkSelection> selections, int quartermasterRank);
	std::optional<newHorizonsHeroes::DruidSpecialtyRules> getDruidSpecialtyRules(
		newHorizonsHeroes::DruidSpecialtyKind specialty) const;
	int64_t getHighLoreManaBonus() const;
	int64_t getHighLoreManaBonus(int knowledge) const;
	int64_t getBottomlessMindManaBonus() const;
	int getMasterSpellwardExtraBasisPoints(int ordinaryBasisPoints) const;
	/// Only the captured exact native Daremyth producer contributes this Luck.
	int getFortuneChildLuckBonus() const;
	int getArcanePreparationPercent() const;
	int32_t getArcanePreparationBufferBonus() const;
	const JsonNode & getCapabilityRules() const { return capabilityRules; }
	std::shared_ptr<const nativeRules::CapturedRuleDocument> getCapturedCapabilityRules() const { return capabilityRules.owner(); }
	const nativeRules::CompiledCapabilityRules * compiledCapabilities() const
	{
		return capabilityRules.owner() ? capabilityRules.owner()->capabilities().get() : nullptr;
	}
	const nativeRules::CompiledDevelopmentRules * compiledDevelopment() const
	{
		const auto * rules = primaryGrowthRules.development();
		return rules ? rules : &nativeRules::CompiledDevelopmentRules::absent();
	}
	const nativeRules::CompiledMasteryRules * compiledMastery() const { return masteryState.rules.mastery(); }
	const nativeRules::CompiledLeadershipRules * compiledLeadership() const
	{
		const auto * capabilities = compiledCapabilities();
		return capabilities ? capabilities->leadership() : nullptr;
	}
	int getCapturedSiegeOutput(int rating, const std::string & output) const;
	/// Read-only owning-world Order policy; battle projections use their callback snapshot.
	const JsonNode & getHeroOrderRules() const;
	std::optional<newHorizonsHeroes::CommandRules> getArmyCommandRules() const;
	std::optional<newHorizonsHeroes::CommandValue> getArmyCommand() const;
	const newHorizonsHeroes::CommandState & getCommandState() const { return commandState; }
	newHorizonsHeroes::CommandCreatureTraits getCommandCreatureTraits(CreatureID creature) const;
	newHorizonsHeroes::CommandPlacementError getCommandSlotEligibility(SlotID slot, CreatureID creature) const;
	newHorizonsHeroes::CommandPlacementError getCommandSlotEligibility(SlotID slot, CreatureID creature,
		bool intrinsicAssimilation) const;
	std::optional<newHorizonsHeroes::CommandSlotModifiers> getCommandSlotModifiers(SlotID slot) const;
	/// Packet/initialization adapters only; advancement/query ownership stays on the simulation thread.
	size_t captureCommandProgression();
	void initializeCommandProgression();
	void normalizeStartingCommandArmy();
	/// What worn items added to today's Movement. Without a record every item worn now counts as worn since morning.
	ItemDay getItemDay() const;
	void recordItemDay(std::optional<ItemDay> day);
	const HeroOutfits & getOutfits() const { return outfits; }
	void setOutfits(HeroOutfits value) { outfits = std::move(value); }
	bool wasWornAtDawn(ArtifactID item) const;
	bool acceptsBonus(const Bonus & bonus) const override;
	const HeroChoiceQueue & getChoices() const { return choices; }
	/// For the packs that change the choices of every game state copy alike.
	HeroChoiceQueue & accessChoices() { return choices; }
	/// The level up to which this hero's choices have been opened; levels above it only wait in the queue.
	int32_t openedLevel() const { return choices.openedLevel(static_cast<int32_t>(level)); }
	/// The two champion classes of this hero's base class, or null under rules without them.
	const newHorizonsHeroes::ChampionClassRules * getChampionClassRules() const;
	/// The chosen champion class, or null.
	const newHorizonsHeroes::ChampionClass * getChampionClass() const;
	/// Whether the hero has reached the champion level and has not chosen yet.
	bool canChooseChampionClass() const;
	void chooseChampionClass(const std::string & id);
	/// Scenario transfer: takes over an earlier choice, or none.
	void restoreChampionClass(const std::string & id);
	void validateChampionClass() const;
	/// A hero whose level was set back below the champion level chooses again when it reaches that level.
	void dropChampionClassBelowItsLevel();
	/// Worn items, without the spellbook and war machines. A combined item counts as the number of its parts.
	int wornItemCount() const;
	JsonNode choicesToJson() const;
	void restoreChoices(const JsonNode & node);
	void beginCommandLevelEvent();
	bool hasPendingCommandLevelEvent() const { return commandLevelEventPending; }
	void completeCommandLevelEvent(uint32_t acquiredLevel, int authorityRank);
	void selectCommandEnhancement(int64_t milestone, newHorizonsHeroes::CommandEnhancement enhancement);
	JsonNode commandProgressionToJson() const;
	void restoreCommandProgression(const JsonNode & node);
	void validateCommandSerialization() const;
	const newHorizonsHeroes::MasteryState & getMasteryState() const { return masteryState; }
	const newHorizonsHeroes::PerkState & getPerkState() const { return perkState; }
	const nativeRules::PreparedPilotPerks * getPreparedPilotPerks() const { return preparedPilotPerks.get(); }
	const nativeRules::PreparedPilotCreature * getPreparedCreatureMechanics() const { return preparedCreatureMechanics.get(); }
	/// Rebuild immutable definitions only from this hero's admitted captured rows.
	void rebuildPreparedNativeRules();
	/// Immutable offer context derived only from captured primary-growth rules.
	newHorizonsHeroes::PerkState::OfferWeightContext getPerkOfferWeightContext() const;
	int32_t getNewHorizonsInvestorDailyGold() const { return newHorizonsInvestorDailyGold; }
	void setNewHorizonsInvestorDailyGold(int32_t value)
	{
		static constexpr int32_t goldPerInvestorStep = 50;
		static constexpr int32_t maximumInvestorDailyGold = 250;
		if(value < 0 || value > maximumInvestorDailyGold || value % goldPerInvestorStep != 0)
			throw std::runtime_error("Invalid New Horizons Investor daily Gold snapshot");
		newHorizonsInvestorDailyGold = value;
	}
	using DemonicReserve = std::map<CreatureID, TQuantity>;
	const DemonicReserve & getDemonicReserve() const { return demonicReserve; }
	TQuantity getDemonicReserveCount(CreatureID creature) const
	{
		const auto found = demonicReserve.find(creature);
		return found == demonicReserve.end() ? 0 : found->second;
	}
	void setDemonicReserve(DemonicReserve value) { demonicReserve = std::move(value); }
	bool hasNewHorizonsAdventureSpellCastToday() const { return newHorizonsAdventureSpellState.castToday; }
	void setNewHorizonsAdventureSpellCastToday(bool value) { newHorizonsAdventureSpellState.castToday = value; }
	void resetNewHorizonsAdventureSpellCastToday() { newHorizonsAdventureSpellState.castToday = false; }
	bool hasUsedNewHorizonsCastleGateToday(int32_t day) const { return newHorizonsCastleGateLastUseDay == day; }
	void markNewHorizonsCastleGateUsed(int32_t day) { newHorizonsCastleGateLastUseDay = day; }
	int32_t getTrainingDrillLastWeek() const { return trainingDrillLastWeek; }
	void setTrainingDrillLastWeek(int32_t week)
	{
		if(week < -1)
			throw std::runtime_error("Invalid Reinforcement Drill use week");
		trainingDrillLastWeek = week;
	}
	void validateRecruitmentTrainingSerialization() const
	{
		CCreatureSet::validateTrainingSerialization();
		if(trainingDrillLastWeek < -1)
			throw std::runtime_error("Invalid Reinforcement Drill use week");
	}
	int32_t getNewHorizonsPursuitMarchLastUseDay() const { return newHorizonsPursuitMarchLastUseDay; }
	bool hasUsedNewHorizonsPursuitMarchToday(int32_t day) const { return newHorizonsPursuitMarchLastUseDay == day; }
	void setNewHorizonsPursuitMarchLastUseDay(int32_t day)
	{
		if(day < -1)
			throw std::runtime_error("Invalid New Horizons Pursuit March use day");
		newHorizonsPursuitMarchLastUseDay = day;
	}
	int32_t getNewHorizonsForcedMarchLastUseDay() const { return newHorizonsForcedMarchLastUseDay; }
	int32_t getNewHorizonsForcedMarchPenaltyDay() const { return newHorizonsForcedMarchPenaltyDay; }
	void setNewHorizonsForcedMarchState(int32_t lastUseDay, int32_t penaltyDay)
	{
		if(!isValidNewHorizonsForcedMarchState(lastUseDay, penaltyDay))
			throw std::runtime_error("Invalid New Horizons Forced March state");
		newHorizonsForcedMarchLastUseDay = lastUseDay;
		newHorizonsForcedMarchPenaltyDay = penaltyDay;
	}
	bool hasUsedNewHorizonsMuster(int32_t week) const { return getNewHorizonsMusterUsesThisWeek(week) > 0; }
	int32_t getNewHorizonsMusterLastWeek() const { return newHorizonsMusterLastWeek; }
	int32_t getNewHorizonsMusterUsesThisWeek(int32_t week) const
	{
		return newHorizonsMusterLastWeek == week ? newHorizonsMusterUsesThisWeek : 0;
	}
	void markNewHorizonsMusterUsed(int32_t week, int32_t usesThisWeek = 1)
	{
		if(week < 0)
		{
			newHorizonsMusterLastWeek = -1;
			newHorizonsMusterUsesThisWeek = 0;
			return;
		}
		newHorizonsMusterLastWeek = week;
		newHorizonsMusterUsesThisWeek = std::clamp<int32_t>(usesThisWeek, 0, 2);
	}
	int32_t getNewHorizonsLearningMentorLastWeek() const { return newHorizonsLearningMentorLastWeek; }
	int32_t getNewHorizonsLegendaryReputationLastMonth() const { return newHorizonsLegendaryReputationLastMonth; }
	bool canUseNewHorizonsLegendaryReputation(int32_t month) const;
	void markNewHorizonsLegendaryReputationUsed(int32_t month);
	void validateNewHorizonsLegendaryReputationSerialization(int32_t currentMonth = -1) const;
	int32_t getNewHorizonsRecruitersContactsLastWeek() const { return newHorizonsRecruitersContactsLastWeek; }
	void markNewHorizonsRecruitersContactsUsed(int32_t week);
	void validateNewHorizonsRecruitersContactsSerialization() const;
	const std::set<ObjectInstanceID> & getNewHorizonsSageGuildVisits() const { return newHorizonsSageGuildVisits; }
	void markNewHorizonsSageGuildVisit(ObjectInstanceID town);
	void validateNewHorizonsSageSerialization() const;
	int64_t getNewHorizonsLastAcceptedCombatDay() const { return newHorizonsLastAcceptedCombatDay; }
	void setNewHorizonsLastAcceptedCombatDay(int64_t day)
	{
		if(day < -1 || day > std::numeric_limits<uint32_t>::max())
			throw std::runtime_error("Invalid accepted combat day");
		newHorizonsLastAcceptedCombatDay = day;
	}
	void validateRecoverySpecialtyStateSerialization() const
	{
		if(newHorizonsLastAcceptedCombatDay < -1 || newHorizonsLastAcceptedCombatDay > std::numeric_limits<uint32_t>::max())
			throw std::runtime_error("Invalid accepted combat day");
	}
	int32_t getNewHorizonsScholarWeek() const { return newHorizonsScholarWeek; }
	const std::vector<ObjectInstanceID> & getNewHorizonsScholarPartners() const { return newHorizonsScholarPartners; }
	static bool isValidNewHorizonsScholarState(ObjectInstanceID hero, int32_t week, const std::vector<ObjectInstanceID> & partners);
	void validateNewHorizonsScholarSerialization() const
	{
		if(!isValidNewHorizonsScholarState(id, newHorizonsScholarWeek, newHorizonsScholarPartners))
			throw std::runtime_error("Invalid New Horizons Scholar state");
	}
	void markNewHorizonsScholarMeeting(ObjectInstanceID partner, int32_t week);
	bool hasNewHorizonsScholarMeeting(ObjectInstanceID partner, int32_t week) const;
	bool canExchangeNewHorizonsScholarWith(const CGHeroInstance & partner, int32_t week) const;
	std::optional<SpellID> getNewHorizonsScholarSpellFor(const CGHeroInstance & recipient) const;
	/// Pure selector; callers establish ordinary legality and captured directional budget.
	std::vector<SpellID> getNewHorizonsScholarSpellsFor(const CGHeroInstance & recipient, size_t maximumSpells) const;
	bool hasUsedNewHorizonsLearningMentor(int32_t week) const { return newHorizonsLearningMentorLastWeek == week; }
	using LearningMentorRecipients = std::array<ObjectInstanceID, 2>;
	const LearningMentorRecipients & getNewHorizonsLearningMentorRecipients() const { return newHorizonsLearningMentorRecipients; }
	static bool isValidNewHorizonsLearningMentorState(ObjectInstanceID heroId, int32_t week,
		const LearningMentorRecipients & recipients);
	void setNewHorizonsLearningMentorState(int32_t week, const LearningMentorRecipients & recipients);
	void markNewHorizonsLearningMentorUsed(int32_t week)
	{
		setNewHorizonsLearningMentorState(week < 0 ? -1 : week, {ObjectInstanceID::NONE, ObjectInstanceID::NONE});
	}
	/// Shared candidate/quota rule; callers must additionally establish allied ownership.
	bool canGrantNewHorizonsLearningMentorTo(const CGHeroInstance & recipient, int32_t week) const;
	bool hasNewHorizonsLearningMentorUseFor(ObjectInstanceID recipientId, int32_t week) const;
	TExpType getNewHorizonsLearningMentorExperiencePerLevel() const;
	int32_t getNewHorizonsLandSurveyorLastWeek() const { return newHorizonsLandSurveyorLastWeek; }
	int32_t getNewHorizonsHoarderLastWeek() const { return newHorizonsHoarderLastWeek; }
	bool hasUsedNewHorizonsLandSurveyor(int32_t week) const { return newHorizonsLandSurveyorLastWeek == week; }
	int32_t getNewHorizonsProspectorLastWeek() const { return newHorizonsProspectorLastWeek; }
	bool hasUsedNewHorizonsProspector(int32_t week) const { return newHorizonsProspectorLastWeek == week; }
	ObjectInstanceID getNewHorizonsMagnateLastTown() const { return newHorizonsMagnateLastTown; }
	int32_t getNewHorizonsMagnateVisitWeek() const { return newHorizonsMagnateVisitWeek; }
	void recordNewHorizonsMagnateTownVisit(ObjectInstanceID town, int32_t week)
	{
		if(town.getNum() < 0 || week < 0)
			throw std::runtime_error("Invalid New Horizons Magnate town visit");
		newHorizonsMagnateLastTown = town;
		newHorizonsMagnateVisitWeek = week;
	}
	void validateNewHorizonsMagnateSerialization() const
	{
		if((newHorizonsMagnateLastTown == ObjectInstanceID::NONE) != (newHorizonsMagnateVisitWeek == -1)
			|| newHorizonsMagnateVisitWeek < -1 || newHorizonsMagnateLastTown.getNum() < -1)
			throw std::runtime_error("Invalid New Horizons Magnate visit receipt");
	}
	/// Peacemaker, or an item that does the same: one neutral army a week lets the hero pass.
	bool mayPassNeutralArmies() const;
	int32_t getNewHorizonsPeacemakerLastWeek() const { return newHorizonsPeacemakerLastWeek; }
	ObjectInstanceID getNewHorizonsPacifiedCreatureId() const { return newHorizonsPacifiedCreatureId; }
	/// Whether no passage is left now: once a week, or once a day with an item that says so.
	bool hasSpentPassage(int32_t week) const;
	bool hasUsedNewHorizonsPeacemaker(int32_t week) const { return week >= 0 && newHorizonsPeacemakerLastWeek == week; }
	bool isNewHorizonsCreaturePacified(ObjectInstanceID creatureId, int32_t week) const
	{
		return week >= 0 && newHorizonsPeacemakerLastWeek == week
			&& newHorizonsPacifiedCreatureId != ObjectInstanceID::NONE
			&& newHorizonsPacifiedCreatureId == creatureId
			&& mayPassNeutralArmies();
	}
	int32_t getNewHorizonsTributeLastWeek() const { return newHorizonsTributeLastWeek; }
	bool hasUsedNewHorizonsTribute(int32_t week) const { return week >= 0 && newHorizonsTributeLastWeek == week; }
	int32_t getNewHorizonsRecruitmentPactExpiryDay() const { return newHorizonsRecruitmentPactExpiryDay; }
	bool hasNewHorizonsRecruitmentPact(int32_t currentDay) const
	{
		return currentDay >= 0 && newHorizonsRecruitmentPactExpiryDay >= 0
			&& currentDay <= newHorizonsRecruitmentPactExpiryDay
			&& hasActivePerk("new-horizons:diplomacy", "new-horizons:diplomacy.recruitmentPact");
	}
	void setNewHorizonsDiplomacyState(int32_t peacemakerLastWeek, ObjectInstanceID pacifiedCreatureId,
		int32_t tributeLastWeek, int32_t pactExpiryDay = -1)
	{
		if(!isValidNewHorizonsDiplomacyState(peacemakerLastWeek, pacifiedCreatureId, tributeLastWeek, pactExpiryDay))
			throw std::runtime_error("Invalid New Horizons Diplomacy weekly state");
		newHorizonsPeacemakerLastWeek = peacemakerLastWeek;
		newHorizonsPacifiedCreatureId = pacifiedCreatureId;
		newHorizonsTributeLastWeek = tributeLastWeek;
		newHorizonsRecruitmentPactExpiryDay = pactExpiryDay;
	}
	int getPerkSkillRank(const std::string & skillId) const;
	bool hasActivePerk(const std::string & skillId, const std::string & perkId) const;
	newHorizonsHeroes::PerkId getPerkId(std::string_view skill, std::string_view perk) const;
	bool hasActivePerk(const newHorizonsHeroes::PerkId & perk) const;
	bool hasActivePerk(newHorizonsHeroes::BuiltinCombatPerk perk) const;
	/// New Horizons Necromancy is a separate saved-rules path.  Legacy heroes
	/// retaining core:necromancy continue through calculateNecromancy().
	bool usesNewHorizonsNecromancy() const;
	int getNewHorizonsNecromancyRank() const;
	/// Active percentage points from a visited Necromancy Amplifier under captured New Horizons rules.
	int32_t getNewHorizonsNecromancyAmplifierBonusPercent() const;
	void applyPerkSelection(const newHorizonsHeroes::PerkSelection & selection);
	std::optional<newHorizonsHeroes::MasteryView> getMasteryView() const;
	void captureMasteryEligibility(uint32_t nextLevel);
	void captureMasteryEligibility(uint32_t nextLevel, bool artilleryExpertBeforeGain, bool logisticsExpertBeforeGain = false);
	std::optional<newHorizonsHeroes::MasteryOffer> prepareMasteryOffer() const;
	void applyMasteryOffer(const newHorizonsHeroes::MasteryOffer & offer);
	void applyMasteryChoice(uint64_t sequence, int choice);
	void refreshMasteryBonuses();
	std::optional<newHorizonsHeroes::LeadershipCapacity> getLeadershipCapacity() const;
	std::optional<newHorizonsHeroes::SiegeCapabilities> getSiegeCapabilities() const;
	/// Read-only projection for AI army exchanges; does not attach or transfer units.
	std::optional<newHorizonsHeroes::LeadershipCapacity> getLeadershipCapacity(const CCreatureSet & army) const;
	std::optional<newHorizonsHeroes::LeadershipSlotCapacity> getLeadershipSlotCapacity(CreatureID creature) const;

	/// Returns true if hero has free secondary skill slot.
	bool canLearnSkill() const;
	bool canLearnSkill(const SecondarySkill & which) const;

	void setExperience(si64 value, ChangeValueMode mode);
	void setPrimarySkill(PrimarySkill primarySkill, si64 value, ChangeValueMode mode);
	newHorizonsHeroes::PrimarySkillChange projectPrimarySkillChange(PrimarySkill primarySkill, si64 value, ChangeValueMode mode) const;
	void setSecSkillLevel(const SecondarySkill & which, int val, ChangeValueMode mode); // abs == 0 - changes by value; 1 - sets to value
	void levelUp(const std::array<int, GameConstants::PRIMARY_SKILLS> & gains = {});

	void setMovementPoints(int points);
	int movementPointsRemaining() const;
	int movementPointsLimit() const;
	//cached version is much faster, TurnInfo construction is costly
	int movementPointsLimitCached(const EPathfindingLayer & layer, const TurnInfo * ti) const;

	int movementPointsAfterEmbark(int MPsBefore, int basicCost, bool disembark, const TurnInfo * ti,
		bool projectedLighthouse = false) const;

	std::unique_ptr<TurnInfo> getTurnInfo(int days, const CCreatureSet * projectedArmy = nullptr) const;

	/// How much stronger the hero's army is for the Attack and Defense it receives from the hero.
	double getArmyAttributeStrength() const;
	double getOrderStrength() const; // the better of two stances, for a hero with New Horizons growth
	double getFightingStrength() const; // Attack and Defense on the army and, with New Horizons growth, the stance
	double getMagicStrength() const; // takes knowledge / spell power skill but also current mana, whether the hero owns a spell-book and whether that books contains anything into account
	double getHeroStrength() const; // includes fighting and magic strength

	/// Returns true if 'left' hero is stronger than 'right' when considering campaign transfer priority
	static bool compareCampaignValue(const CGHeroInstance * left, const CGHeroInstance * right);
	uint64_t getValueForDiplomacy() const;
	/// Army strength as seen by neutral creatures and Thieves Guild - may be scaled by artifacts such as Diplomat's Cloak
	/// Only the creatures that would fight; see newHorizonsHeroes::fightingTroops.
	ui64 getArmyStrength(int fortLevel = 0) const override;
	uint64_t getArmyStrengthPerceivedByOthers() const;

	ui64 getTotalStrength() const; // includes fighting strength and army strength
	TExpType calculateXp(TExpType exp) const; //apply learning skill
	TExpType calculateXp(TExpType exp, int32_t additionalPercent) const;
	int getBasePrimarySkillValue(PrimarySkill which) const; //the value of a base-skill without items or temporary bonuses
	/// Authored base value before captured-policy bounds, for read-only map previews.
	int getRawBasePrimarySkillValue(PrimarySkill which) const;
	/// Durable inscribed IDs, including map loader sentinels; no derived grants.
	const std::set<SpellID> & getRawStartingSpellIds() const;

	CStackBasicDescriptor calculateNecromancy (const BattleResult &battleResult) const;
	EDiggingStatus diggingStatus() const;

	//////////////////////////////////////////////////////////////////////////

	const CHeroClass * getHeroClass() const;
	HeroClassID getHeroClassID() const;

	const CHero * getHeroType() const;
	HeroTypeID getHeroTypeID() const;
	/// Uses the saved New Horizons creature-line specialty rules only when this
	/// instance carries their persistent conversion markers.
	newHorizonsHeroes::SpecialtyPresentation getSpecialtyPresentation() const;
	std::string getSpecialtyDescriptionTranslated() const;
	/// Returns the saved New Horizons damage-specialty component bonus only
	/// when this hero has the matching persistent local conversion marker.
	int getDamageSpellSpecialtyBonusPercent(SpellID spell) const;
	/// Returns the saved New Horizons non-damage spell-specialty component bonus
	/// only when this hero has the matching persistent local conversion marker.
	int getNonDamageSpellSpecialtyBonusPercent(SpellID spell) const;
	/// Returns the saved New Horizons core Skill-specialty bonus only when this
	/// hero has the matching persistent local conversion marker.
	int getSkillSpecialtyCoreBonusPercent(SecondarySkill skill) const;
	void setHeroType(HeroTypeID type);

	bool isGarrisoned() const;
	const CGTownInstance * getVisitedTown() const;
	CGTownInstance * getVisitedTown();
	void setVisitedTown(const CGTownInstance * town, bool garrisoned);

	const CCommanderInstance * getCommander() const;
	CCommanderInstance * getCommander();

	void initObj(IGameRandomizer & gameRandomizer) override;
	void initHero(IGameRandomizer & gameRandomizer, bool isFake = false);
	void initHero(IGameRandomizer & gameRandomizer, const HeroTypeID & SUBID, bool isFake = false);

	ArtPlacementMap putArtifact(const ArtifactPosition & pos, const CArtifactInstance * art) override;
	void removeArtifact(const ArtifactPosition & pos) override;
	void initExp(vstd::RNG & rand);
	void initArmy(vstd::RNG & rand, IArmyDescriptor *dst = nullptr);
	bool requestsDefaultStartingEquipment() const { return defaultStartingEquipmentRequested; }
	/// Preserve explicit empty map equipment independently from default creation.
	void serializeJsonArtifacts(JsonSerializeFormat & handler, const std::string & fieldName, CMap * map);
	void pushPrimSkill(PrimarySkill which, int val);
	ui8 maxlevelsToMagicSchool() const;
	ui8 maxlevelsToWisdom() const;
	void recreateSecondarySkillsBonuses();
	void updateSkillBonus(const SecondarySkill & which, int val);

	void fillUpgradeInfo(UpgradeInfo & info, const CStackInstance &stack) const override;

	bool hasVisions(const CGObjectInstance * target, BonusSubtypeID masteryLevel) const;
	/// If this hero perishes, the scenario is failed
	bool isMissionCritical() const;

	CGHeroInstance(IGameInfoCallback *cb);
	virtual ~CGHeroInstance();

	PlayerColor getOwner() const override;

	///ArtBearer
	ArtBearer bearerType() const override;

	///IBonusBearer
	CBonusSystemNode & whereShouldBeAttached(CGameState & gs) override;
	std::string nodeName() const override;
	si32 manaLimit() const override;
	si32 manaLimitForKnowledge(int knowledge, int legacyPercentage) const;

	///IConstBonusProvider
	const IBonusBearer* getBonusBearer() const override;

	///spells::Caster
	int32_t getCasterUnitId() const override;
	int32_t getSpellSchoolLevel(const spells::Spell * spell, SpellSchool * outSelectedSchool = nullptr) const override;
	int64_t getSpellBonus(const spells::Spell * spell, int64_t base, const battle::Unit * affectedStack) const override;
	/// The bonuses of getSpellBonus added up, for rules where the bonuses to spell damage add.
	int32_t getSpellBonusPercent(const spells::Spell * spell, const battle::Unit * affectedStack) const;
	int32_t getElementalSpellDamageBonus(SpellDamageElement element) const override;
	int64_t getSpecificSpellBonus(const spells::Spell * spell, int64_t base) const override;

	int32_t getEffectLevel(const spells::Spell * spell) const override;
	int32_t getEffectPower(const spells::Spell * spell) const override;
	int32_t getEffectPowerDivisor(const spells::Spell * spell) const override;
	int32_t getEnchantPower(const spells::Spell * spell) const override;
	int64_t getEffectValue(const spells::Spell * spell) const override;
	int64_t getEffectRange(const spells::Spell * spell) const override;

	PlayerColor getCasterOwner() const override;
	const CGHeroInstance * getHeroCaster() const override;

	std::string getCasterNameTextID() const override;
	void getCastDescription(const spells::Spell * spell, const battle::Units & attacked, MetaString & text) const override;
	void spendMana(ServerCallback * server, const int spellCost) const override;

	void updateAppearance();

	void pickRandomObject(IGameRandomizer & gameRandomizer) override;
	void onHeroVisit(IGameEventCallback & gameEvents, const CGHeroInstance * h) const override;
	MetaString getObjectName() const override;
	MetaString getHoverText(PlayerColor player) const override;
	MetaString getMovementPointsTextIfOwner(PlayerColor player) const;

	TObjectTypeHandler getObjectHandler() const override;

	void afterAddToMap(CMap * map) override;
	void afterRemoveFromMap(CMap * map) override;
	void restoreBonusSystem(CGameState & gs) override;

	void updateFrom(const JsonNode & data) override;

	bool isCoastVisitable() const override;
	bool isBlockedVisitable() const override;
	BattleField getBattlefield() const override;

	bool isCampaignYog() const;
	bool isCampaignGem() const;

protected:
	void setPropertyDer(ObjProperty what, ObjPropertyID identifier) override;//synchr
	///common part of hero instance and hero definition
	void serializeCommonOptions(JsonSerializeFormat & handler);

	void serializeJsonOptions(JsonSerializeFormat & handler) override;

private:
	friend class CGameState;
	template<typename Handler, typename Owner> friend class nativeRules::CapturedRuleOwnerEnvelope;
	nativeRules::CapturedRuleSetId capturedRuleSetId = 0;
	void admitCapturedRuleSet(nativeRules::CapturedRulePool & pool);
	void captureDefaultCreatureLineTarget();
	nativeRules::CapturedRuleSetId findCapturedRuleSet(const nativeRules::CapturedRulePool & pool) const;
	void restoreCapturedRuleSet(const nativeRules::CapturedRulePool & pool, nativeRules::CapturedRuleSetId id);
	bool capabilityRulesCaptured = false;
	bool captureInitialDevelopmentRules(bool isFake);
	nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::ResolvedCapability> capabilityRules;
	newHorizonsHeroes::CommandState commandState;
	/// The opened level still waits for its Skill or perk choice before it earns Command.
	bool commandLevelEventPending = false;
	HeroChoiceQueue choices;
	std::optional<ItemDay> itemDay;
	HeroOutfits outfits;
	/// ChampionClass::id. Its bonuses are saved with the hero's other bonuses.
	std::string championClass;
	void refreshChampionBonuses();
	/// Gives the passive that counts worn items its new amounts.
	void wornItemsChanged();
	bool masteryRulesCaptured = false;
	newHorizonsHeroes::MasteryState masteryState;
	bool perkRulesCaptured = false;
	newHorizonsHeroes::PerkState perkState;
	std::shared_ptr<const nativeRules::PreparedPilotPerks> preparedPilotPerks;
	std::shared_ptr<const nativeRules::PreparedPilotCreature> preparedCreatureMechanics;
	/// Investor's fixed per-day bonus captured from the owner's treasury at week start.
	int32_t newHorizonsInvestorDailyGold = 0;
	// Loader-only creation intent; binary/crossover snapshots are never fresh default requests.
	bool defaultStartingEquipmentRequested = true;
	bool usesGuaranteedDefaultTent() const;
	void initializeDefaultStartingEquipment(bool creationInitialization);
	void initializeBasicStartingEquipment(bool isFake);
	bool primaryGrowthCaptured = false;
	nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::ResolvedDevelopment> primaryGrowthRules;
	newHorizonsMagic::AdventureSpellState newHorizonsAdventureSpellState;
	int32_t newHorizonsCastleGateLastUseDay = -1;
	int32_t newHorizonsPursuitMarchLastUseDay = -1;
	int32_t trainingDrillLastWeek = -1;
	int32_t newHorizonsForcedMarchLastUseDay = -1;
	int32_t newHorizonsForcedMarchPenaltyDay = -1;
	int32_t newHorizonsMusterLastWeek = -1;
	int32_t newHorizonsMusterUsesThisWeek = 0;
	int32_t newHorizonsLearningMentorLastWeek = -1;
	int64_t newHorizonsLastAcceptedCombatDay = -1;
	int32_t newHorizonsScholarWeek = -1;
	std::vector<ObjectInstanceID> newHorizonsScholarPartners;
	int32_t newHorizonsRecruitersContactsLastWeek = -1;
	int32_t newHorizonsLegendaryReputationLastMonth = -1;
	std::set<ObjectInstanceID> newHorizonsSageGuildVisits;
	LearningMentorRecipients newHorizonsLearningMentorRecipients{ObjectInstanceID::NONE, ObjectInstanceID::NONE};
	int32_t newHorizonsLandSurveyorLastWeek = -1;
	int32_t newHorizonsHoarderLastWeek = -1;
	int32_t newHorizonsProspectorLastWeek = -1;
	ObjectInstanceID newHorizonsMagnateLastTown = ObjectInstanceID::NONE;
	int32_t newHorizonsMagnateVisitWeek = -1;
	int32_t newHorizonsPeacemakerLastWeek = -1;
	ObjectInstanceID newHorizonsPacifiedCreatureId = ObjectInstanceID::NONE;
	int32_t newHorizonsTributeLastWeek = -1;
	int32_t newHorizonsRecruitmentPactExpiryDay = -1;
	DemonicReserve demonicReserve;
	std::array<int, GameConstants::PRIMARY_SKILLS> lastPrimaryGains{};
	void levelUpAutomatically(IGameRandomizer & gameRandomizer);
	void attachCommanderToArmy();
	bool isNewHorizonsSpellExcluded(const SpellID & spell) const;
	static bool isValidNewHorizonsDiplomacyState(int32_t peacemakerLastWeek,
		ObjectInstanceID pacifiedCreatureId, int32_t tributeLastWeek, int32_t pactExpiryDay = -1)
	{
		return peacemakerLastWeek >= -1 && tributeLastWeek >= -1 && pactExpiryDay >= -1
			&& (pacifiedCreatureId == ObjectInstanceID::NONE
				|| (pacifiedCreatureId.hasValue() && peacemakerLastWeek >= 0));
	}
	static bool isValidNewHorizonsForcedMarchState(int32_t lastUseDay, int32_t penaltyDay)
	{
		return lastUseDay >= -1 && penaltyDay >= -1
			&& (penaltyDay == -1 || (lastUseDay >= 0 && penaltyDay == lastUseDay));
	}

public:
	std::string getHeroTypeName() const;
	void setHeroTypeName(const std::string & identifier);

	void serializeJsonDefinition(JsonSerializeFormat & handler);

	template <typename Handler> void serialize(Handler &h)
	{
		if(h.saving)
		{
			newHorizonsEstates::validateHoarderReceipt(newHorizonsHoarderLastWeek);
			validateCommandSerialization();
			validateDefaultCreatureLineSerialization();
			validateHeroBonusSerialization(BonusSerializationContext::fromHandler(h));
			validateRecoverySpecialtyStateSerialization();
			if(heroMagicNeedsCheck(h, getMagicRules()))
			{
				newHorizonsMagic::validateCanonicalSpellClausesSerialization(getMagicRules(), true, true);
				newHorizonsMagic::validateTravelDayEndSerialization(getMagicRules(), true, true);
			}
			validateProtectedAdventureMobilitySerialization();
			validateRecruitmentTrainingSerialization();
			validateNewHorizonsMagnateSerialization();
			if(newHorizonsProspectorLastWeek < -1)
				throw std::runtime_error("Invalid New Horizons Prospector receipt");
			validateNewHorizonsScholarSerialization();
			validateNewHorizonsRecruitersContactsSerialization();
			validateNewHorizonsLegendaryReputationSerialization();
			validateNewHorizonsSageSerialization();
			if(!isValidNewHorizonsLearningMentorState(id, newHorizonsLearningMentorLastWeek,
				newHorizonsLearningMentorRecipients))
				throw std::runtime_error("Invalid New Horizons Learning Mentor state");
			if(!isValidNewHorizonsDiplomacyState(newHorizonsPeacemakerLastWeek,
				newHorizonsPacifiedCreatureId, newHorizonsTributeLastWeek, newHorizonsRecruitmentPactExpiryDay))
				throw std::runtime_error("Invalid New Horizons Diplomacy weekly state");
			if(!isValidNewHorizonsForcedMarchState(newHorizonsForcedMarchLastUseDay,
				newHorizonsForcedMarchPenaltyDay))
				throw std::runtime_error("Invalid New Horizons Forced March state");
			setNewHorizonsPursuitMarchLastUseDay(newHorizonsPursuitMarchLastUseDay);
			setNewHorizonsInvestorDailyGold(newHorizonsInvestorDailyGold);
		}
		if(!h.saving)
			spellPointCapacityRevision.reset();
		nativeRules::CapturedRuleOwnerEnvelope<Handler, CGHeroInstance> rulesEnvelope(h, *this);
		h & static_cast<CArmedInstance&>(*this);
		h & static_cast<CArtifactSet&>(*this);
		h & exp;
		h & level;
		h & nameCustomTextId;
		h & biographyCustomTextId;
		h & customPortraitSource;
		{
			int32_t normal = spellPointsInitialized ? spellPointState.getNormal() : 0;
			int32_t buffer = spellPointState.getBuffer();
			h & normal;
			h & buffer;
			h & spellPointsInitialized;
			if(!h.saving)
			{
				if(spellPointsInitialized && !spellPointState.restoreSnapshot(normal, buffer, std::numeric_limits<int32_t>::max()))
					throw std::runtime_error("Invalid negative Spell Point pool in hero state");
				if(!spellPointsInitialized && (normal != 0 || buffer != 0))
					throw std::runtime_error("Uninitialized hero has nonzero Spell Point pools");
				if(!spellPointsInitialized)
					spellPointState.restoreSnapshot(0, 0, std::numeric_limits<int32_t>::max());
			}
		}
		h & secSkills;
		h & movement;
		h & gender;
		h & inTownGarrison;
		h & spells;
		h & patrol;
		h & moveDir;
		h & tacticFormationEnabled;

		h & visitedTown;
		h & boardedBoat;

		h & commander;
		h & visitedObjects;

		if(h.saving)
			h & primaryGrowthRules;
		else
		{
			nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::ResolvedDevelopment> candidate;
			h & candidate;
			nativeRules::validatePilotCreatures(candidate);
			auto prepared = nativeRules::preparePilotCreature(candidate, getHeroTypeID());
			primaryGrowthRules = std::move(candidate);
			preparedCreatureMechanics = std::move(prepared);
		}
		h & lastPrimaryGains;
		if(!h.saving)
			validateDefaultCreatureLineSerialization();

		if(h.saving) h & capabilityRules;
		else
		{
			nativeRules::CapturedRuleRef<nativeRules::CapturedRuleKind::ResolvedCapability> candidate;
			h & candidate;
			capabilityRules = std::move(candidate);
		}

		h & newHorizonsAdventureSpellState;
		h & newHorizonsCastleGateLastUseDay;
		h & newHorizonsMusterLastWeek;
		h & newHorizonsMusterUsesThisWeek;
		h & newHorizonsLearningMentorLastWeek;
		h & newHorizonsLandSurveyorLastWeek;
		h & newHorizonsProspectorLastWeek;
		if(newHorizonsProspectorLastWeek < -1)
			throw std::runtime_error("Invalid New Horizons Prospector receipt");
		h & newHorizonsMagnateLastTown;
		h & newHorizonsMagnateVisitWeek;
		validateNewHorizonsMagnateSerialization();

		h & newHorizonsPeacemakerLastWeek;
		h & newHorizonsPacifiedCreatureId;
		h & newHorizonsTributeLastWeek;
		h & newHorizonsRecruitmentPactExpiryDay;
		if(!h.saving && !isValidNewHorizonsDiplomacyState(newHorizonsPeacemakerLastWeek,
			newHorizonsPacifiedCreatureId, newHorizonsTributeLastWeek, newHorizonsRecruitmentPactExpiryDay))
			throw std::runtime_error("Invalid New Horizons Diplomacy state");

		h & demonicReserve;
		h & masteryState;
		if(h.saving)
			h & perkState;
		else
		{
			newHorizonsHeroes::PerkState candidate;
			std::shared_ptr<const nativeRules::PreparedPilotPerks> prepared;
			candidate.serialize(h, &prepared);
			perkState = std::move(candidate);
			preparedPilotPerks = std::move(prepared);
		}

		h & newHorizonsInvestorDailyGold;
		if(!h.saving)
			setNewHorizonsInvestorDailyGold(newHorizonsInvestorDailyGold);

		h & newHorizonsForcedMarchLastUseDay;
		h & newHorizonsForcedMarchPenaltyDay;
		if(!h.saving && !isValidNewHorizonsForcedMarchState(newHorizonsForcedMarchLastUseDay,
			newHorizonsForcedMarchPenaltyDay))
			throw std::runtime_error("Invalid New Horizons Forced March state");

		h & newHorizonsLearningMentorRecipients;
		if(!h.saving && !isValidNewHorizonsLearningMentorState(id, newHorizonsLearningMentorLastWeek,
			newHorizonsLearningMentorRecipients))
			throw std::runtime_error("Invalid New Horizons Learning Mentor state");

		h & trainingDrillLastWeek;
		if(!h.saving)
			setTrainingDrillLastWeek(trainingDrillLastWeek);
		h & newHorizonsPursuitMarchLastUseDay;
		if(!h.saving)
			setNewHorizonsPursuitMarchLastUseDay(newHorizonsPursuitMarchLastUseDay);

		h & newHorizonsScholarWeek;
		h & newHorizonsScholarPartners;
		h & newHorizonsLegendaryReputationLastMonth;
		h & newHorizonsRecruitersContactsLastWeek;
		h & newHorizonsSageGuildVisits;
		if(!h.saving)
		{
			validateNewHorizonsScholarSerialization();
			validateNewHorizonsLegendaryReputationSerialization();
			validateNewHorizonsRecruitersContactsSerialization();
			validateNewHorizonsSageSerialization();
			masteryRulesCaptured = true;
			perkRulesCaptured = true;
			primaryGrowthCaptured = true;
			defaultStartingEquipmentRequested = false;
			capabilityRulesCaptured = true;
		}
		if(!h.saving && h.loadingGamestate)
			attachCommanderToArmy();
		h & protectedAdventureFlightLayer;
		if(!h.saving)
			validateProtectedAdventureMobilitySerialization();
		h & newHorizonsLastAcceptedCombatDay;
		if(!h.saving)
			validateRecoverySpecialtyStateSerialization();
		commandState.serialize(h, getArmyCommandRules());
		h & newHorizonsHoarderLastWeek;
		newHorizonsEstates::validateHoarderReceipt(newHorizonsHoarderLastWeek);
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_PENDING_HERO_CHOICES))
		{
			h & choices;
			h & commandLevelEventPending;
		}
		else if(h.saving)
		{
			if(!choices.empty() || commandLevelEventPending)
				throw std::runtime_error("Cannot write pending hero choices to an older format");
		}
		else
		{
			choices = {};
			commandLevelEventPending = false;
		}
		// An older format has no record: every item worn now counts as worn since morning.
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_ITEM_MOVEMENT))
			h & itemDay;
		else if(!h.saving)
			itemDay.reset();
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_OUTFITS))
			h & outfits;
		else if(!h.saving)
			outfits = {};
		h & openingStance;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_CHAMPION_CLASSES))
			h & championClass;
		else if(!h.saving)
			championClass.clear();
		if(!h.saving)
		{
			validateCommandSerialization();
			validateChampionClass();
		}
		rulesEnvelope.verify(*this);
	}
};
