/*
 * CStack.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once
#include "battle/PhysicalPoisonSpellOrigin.h"
#include "bonuses/BonusSerializationContext.h"
#include "battle/NewHorizonsAerialSupremacy.h"
#include "bonuses/Bonus.h"
#include "bonuses/BonusList.h"
#include "bonuses/CBonusSystemNode.h"
#include "CCreatureHandler.h" //todo: remove
#include "battle/BattleHex.h"
#include "mapObjects/CGHeroInstance.h" // for commander serialization

#include "battle/CUnitState.h"
#include "battle/resistance/DamageKind.h"
#include "battle/StackFormSourceIdentity.h"
#include "battle/UnitQueryTerrain.h"
#include "battle/NewHorizonsBloodrage.h"
#include "battle/CommandArmyBonuses.h"

#include <utility>

struct BattleStackAttacked;
class BattleInfo;
class CArmedInstance;

//Represents STACK_BATTLE nodes
class DLL_LINKAGE CStack : public CBonusSystemNode, public battle::CUnitState, public battle::IUnitEnvironment
{
private:
	friend class ProjectedBonusGraph;
	friend battle::StackFormSourceIdentity battle::stackFormSourceIdentity(const CStack & stack);
	friend class battle::PreparedStackStateTransfer;
	friend class battle::PreparedBattleUnitRoots;
	ui32 ID = -1; //unique ID of stack
	CreatureID typeID;
	ui32 baseAmount = -1;

	PlayerColor owner; //owner - player color (255 for neutrals)
	BattleSide side = BattleSide::NONE;

	SlotID slot;  //slot - position in garrison (may be 255 for neutrals/called creatures)
	int64_t battleStartMaximumAggregateHP = 0; //Elemental Rebirth source basis; zero for legacy/ineligible battles
	int64_t rebirthOriginalAggregateHP = 0; //Exact first-generation Rebirth output HP; zero for other stacks

	bool doubleWideCached = false;
	const CCreature * formBonusSource = nullptr; // transient effective native source while polymorphed
	battle::UnitHotStats nativeHotStats; // derived answers keyed by this node's tree version; never saved

public:
	void postDeserialize(const CArmedInstance * army);

	const CStackInstance * base = nullptr; //garrison slot from which stack originates (nullptr for war machines, summoned cres, etc)
	
	BattleHex initialPosition; //position on battlefield; -2 - keep, -3 - lower tower, -4 - upper tower

	CStack(const CStackInstance * base, const PlayerColor & O, int I, BattleSide Side, const SlotID & S);
	/// Only `amount` creatures of the stack enter the battle.
	CStack(const CStackInstance * base, TQuantity amount, const PlayerColor & O, int I, BattleSide Side, const SlotID & S);
	CStack(const CStackBasicDescriptor * stack, const PlayerColor & O, int I, BattleSide Side,
		const SlotID & S = SlotID(255), bool hypothetical = false);
	CStack(const CStackBasicDescriptor * stack, const PlayerColor & O, int I, BattleSide Side,
		const SlotID & S, bool hypothetical, UnitQueryTerrain terrain);
	std::optional<TerrainId> getQueryTerrain() const;
	CStack();
	~CStack();

	std::string nodeName() const override;

	// Only the ordinary/delayed queue flags, not a second unit health/state serializer.
	template <typename Handler> void validateRapidResponseSerialization(Handler & h) const
	{
		if((waiting && (!waitedThisTurn || defending)) || (battlecraftWaitMasteryDoubled && !waitedThisTurn))
			throw std::runtime_error("Invalid delayed-activation queue flags");
	}
	void localInit(BattleInfo * battleInfo);
	void afterNewRound(bool isFirstRound = false, bool deferBattleFormRestoration = false);
	bool acceptsBonus(const Bonus & bonus) const override;
	bool mayHaveBonusType(BonusType type) const override;
	battle::UnitHotStatsAccess hotStatsAccess() const override;
	TConstBonusListPtr getAllBonuses(const CSelector & selector, const std::string & cachingStr = {}) const override;
	TConstBonusListPtr getUnstackedBonuses(const CSelector & selector) const override;
	TConstBonusListPtr getBonusesBeforeCreatureAbilitySuppression(
		const CSelector & selector, const std::string & cachingStr = {}, bool unstacked = false) const override;
	std::string getName() const; //plural or singular

	bool canBeHealed() const; //for first aid tent - only harmed stacks that are not war machines
	bool isOnNativeTerrain() const;
	TerrainId getCurrentTerrain() const;

	int32_t unitLevel() const override;
	si32 magicResistance() const override; //include aura of resistance
	std::vector<SpellID> activeSpells() const; //returns vector of active spell IDs sorted by time of cast
	const CGHeroInstance * getMyHero() const; //if stack belongs to hero (directly or was by him summoned) returns hero, nullptr otherwise

	void prepareAttacked(BattleStackAttacked & bsa, vstd::RNG & rand, bool destroyRemains = false,
		battle::DamageProvenance provenance = battle::DamageProvenance::OTHER) const; //requires bsa.damageAmount filled
	static void prepareAttacked(BattleStackAttacked & bsa,
								vstd::RNG & rand,
								const std::shared_ptr<battle::CUnitState> & customState,
								battle::DamageKind kind, // every producer of damage names what it deals
								bool destroyRemains = false,
								bool bypassTemporaryHitPoints = false,
								battle::DamageProvenance provenance = battle::DamageProvenance::OTHER,
								int64_t * postShieldBeforeCasualties = nullptr,
								const battle::DamageContext * context = nullptr); //requires bsa.damageAmount filled

	const CCreature * unitType() const override;
	int32_t unitBaseAmount() const override;
	int64_t getBattleStartMaximumAggregateHP() const override { return battleStartMaximumAggregateHP; }
	int64_t getRebirthOriginalAggregateHP() const override { return rebirthOriginalAggregateHP; }
	/// Capture once after battle-start bonus export. Zero-valued/ineligible stacks remain uncaptured.
	void captureBattleStartMaximumAggregateHP();
	void initializeRebirthOriginalAggregateHP(int64_t originalHP);

	uint32_t unitId() const override;
	BattleSide unitSide() const override;
	PlayerColor unitOwner() const override;
	SlotID unitSlot() const override;
	bool doubleWide() const override { return doubleWideCached;};

	std::string getDescription() const override;
	const BattleInfo * getBattle() const { return battle;}

	bool unitHasAmmoCart(const battle::Unit * unit) const override;
	bool unitMarkedThisAction(const battle::Unit * unit) const override;
	PlayerColor unitEffectiveOwner(const battle::Unit * unit) const override;
	int unitSylvanTacticsSpeed(const battle::Unit * unit, int turn = 0) const override;
	int unitSylvanTacticsInitiativePercent(const battle::Unit * unit) const override;
	int unitFortuneSpeed(const battle::Unit * unit) const override;
	int unitSpeedBonus(const battle::Unit * unit) const override;
	newHorizonsCartEffects::UnitPassives unitCartPassives(const battle::Unit * unit) const override;
	int unitWarfareStatBonus(const battle::Unit * unit) const override;
	bool unitSlowAffectsSpeed(const battle::Unit * unit) const override;
	newHorizonsNecromancy::CombatPassives unitNecromancyPassives(const battle::Unit * unit) const override;
	newHorizonsElementalAttunement::UnitPassives unitElementalAttunement(const battle::Unit * unit) const override;
	int unitAdditionalRetaliations(const battle::Unit * unit) const override;
	int unitBloodragePainIncrement(const battle::Unit * unit) const override;
	bool unitHasVeteranCohesion(const battle::Unit * unit) const override;
	std::optional<int> unitMagicResistance(const battle::Unit * unit) const override;
	std::optional<std::pair<int32_t, int32_t>> unitMoraleLimits(const battle::Unit * unit) const override;

	void spendMana(ServerCallback * server, const int spellCost) const override;
	const IBonusBearer* getBonusBearer() const override;
	
	PlayerColor getOwner() const override
	{
		return this->owner;
	}

	void validateTimedSummonSerialization() const;
	template <typename Handler> void validateParalyzingGazeSerialization(Handler & h) const
	{
		for(const auto & bonus : getExportedBonusList())
			if(bonus) bonus->validateParalyzingGazeSerialization(h);
	}

	template <typename Handler> void validateSerpentsEmbraceSerialization(Handler & h) const
	{
		for(const auto & bonus : getExportedBonusList())
			if(bonus) bonus->validateSerpentsEmbraceSerialization(h);
	}

	template <typename Handler> void validatePetrifyingBloodSerialization(Handler & h) const
	{
		if(petrifyingBloodRound < -1)
			throw std::runtime_error("Cannot serialize Petrifying Blood round receipt");
	}
	template <typename Handler> void validateFrozenSerialization(Handler & h) const
	{
		if(frozenLastAppliedRound() < -1)
			throw std::runtime_error("Invalid Frozen application round");
		for(const auto & bonus : getExportedBonusList())
			if(bonus)
				bonus->validateFrozenSerialization(h);
	}

	template <typename Handler> void validateMoraleActivationSerialization(Handler & h) const
	{
		if(moraleExtraActivation && !hadMorale)
			throw std::runtime_error("Morale activation provenance requires its earned receipt");
	}

	template <typename Handler> void validateHeroicSpiritSerialization(Handler & h) const
	{
		if(heroicSpiritMoralePending && !heroicSpiritRetaliation)
			throw std::runtime_error("Invalid pending Heroic Spirit receipt");
	}

	template <typename Handler> void validateSwiftRebirthSerialization(Handler & h) const
	{
		for(const auto & bonus : getExportedBonusList())
			if(bonus)
				bonus->validateSwiftRebirthSerialization(h);
	}

	void validateVeteranDamageHistorySerialization() const;

	template <typename Handler> void validatePlagueSerialization(Handler & h) const
	{
		for(const auto & bonus : getExportedBonusList())
			if(bonus) bonus->validatePlagueSerialization(h);
	}
	template <typename Handler> void validateTrainingSerialization(Handler & h) const
	{
		for(const auto & bonus : getExportedBonusList())
			bonus->validateTrainingSerialization(h);
		if(base)
			base->validateTrainingSerialization();
	}

	template <typename Handler> void validateOpportunistSerialization(Handler & h) const
	{
		if(pursuitMovementRemaining < 0)
			throw std::runtime_error("Invalid post-attack movement allowance");
	}

	template<typename Handler> void validateWaitActionSerialization(const Handler & h) const
	{
		forestAmbush.validateSerialization(h);
		if(forestAmbush.concealed && (!waiting || !waitedThisTurn))
			throw std::runtime_error("Concealed Forest Ambush requires accepted Wait queue state");
		sylvanAmbush.validateSerialization(h);
		if(sylvanAmbush.concealed && (!waiting || !waitedThisTurn))
			throw std::runtime_error("Concealed Sylvan Ambush requires accepted Wait queue state");
		if((battlecraftOverwatchReadyRound < -1 || battlecraftOverwatchUsedRound < -1))
			throw std::runtime_error("Invalid Overwatch round marker");
	}

	template<typename Handler> void serializeOverwatchState(Handler & h)
	{
		h & battlecraftOverwatchReadyRound;
		h & battlecraftOverwatchUsedRound;
		if(battlecraftOverwatchReadyRound < -1 || battlecraftOverwatchUsedRound < -1)
			throw std::runtime_error("Invalid saved Overwatch round marker");
		if(!h.saving) validateWaitActionSerialization(h);
	}

	template <typename Handler> void validateAerialSupremacySerialization(Handler & h) const
	{
		if(aerialRetaliationRound < -1)
			throw std::runtime_error("Invalid Aerial Supremacy round marker");
	}

	template <typename Handler> void validateSerializationPrefix(Handler & h)
	{
		if(h.saving) commandArmyBonuses::validateSerialization(*this, true);
		if(h.saving)
			validateExportedBonusSerialization(BonusSerializationContext::fromHandler(h));
		if(h.saving) validatePetrifyingBloodSerialization(h);
		if(h.saving)
			validateVeteranDamageHistorySerialization();
		if(h.saving) validateMoraleActivationSerialization(h);
		validateHeroicSpiritSerialization(h);
		if(h.saving)
			validateOpportunistSerialization(h);
		if(h.saving)
			validateTrainingSerialization(h);
		if(h.saving) validatePlagueSerialization(h);
		if(h.saving)
			validateRapidResponseSerialization(h);
		if(h.saving)
		{
			tentRiders.validate(); cartIgnition.validate();
		}
		if(h.saving && (!redemptionShield.empty() || !arcaneWard.empty()))
			throw std::runtime_error("Binary stack descriptors cannot preserve an active Redemption or Arcane Ward shield");
		//this assumes that stack objects is newly created
		//CUnitState is not serialized here except for explicit battle-long fields.
		if(h.saving) validateTimedSummonSerialization();
		if(h.saving) validateParalyzingGazeSerialization(h);
		if(ordinarySpecialtyLastRound < -1)
			throw std::runtime_error("Cannot discard or encode invalid ordinary specialty round state");
		if(h.saving) validateAerialSupremacySerialization(h);
		if(h.saving) validateSerpentsEmbraceSerialization(h);
		if(h.saving)
			validateFrozenSerialization(h);
		if(h.saving)
			validateSwiftRebirthSerialization(h);
		if(h.saving) validateWaitActionSerialization(h);
		if(h.saving)
			confusionState.validateSerialization(h);
		if(h.saving)
		{
			battle::validatePhysicalPoisonSerialization(*this);
		}
		if(h.saving)
			dreadCavalryState.validateSerialization(h);
		if(h.saving && getPhantomRoundsRemaining() > 3)
			throw std::runtime_error("Binary stack descriptors cannot preserve extended Phantom lifetime");
		if(h.saving && getHealth().getResurrected() != 0)
			throw std::runtime_error("Cannot save temporary creature members without their health state");
		if(h.saving && hasCasualtyProvenanceState())
			throw std::runtime_error("Cannot save magical casualty provenance without its health state");
		if(h.saving && !newHorizonsBloodrage::isValidPersonalIncrement(personalBloodrageIncrement))
			throw std::runtime_error("Invalid personal Bloodrage increment");
		if(h.saving && movedDefendStance && !defended())
			throw std::runtime_error("Invalid basic Defend stance without Defending state");
	}

	template <typename Handler> void serialize(Handler & h)
	{
		validateSerializationPrefix(h);
		assert(isIndependentNode());
		h & static_cast<CBonusSystemNode&>(*this);
		h & typeID;
		h & ID;
		h & baseAmount;
		h & owner;
		h & slot;
		h & side;
		h & initialPosition;
		h & completedActionThisRound;
		h & waiting;
		h & waitedThisTurn;
		h & movedThisRound;
		h & defending;
		h & hadMorale;
		h & battlecraftWaitBonusUsed;
		h & battlecraftWaitMasteryDoubled;
		if(!h.saving)
			validateRapidResponseSerialization(h);
		h & luckyOwnAttackSequence;
		h & pursuitMovementRemaining;
		if(pursuitMovementRemaining < 0)
			throw std::runtime_error("Invalid saved post-attack movement allowance");
		h & personalBloodrageIncrement;
		if(!h.saving && !newHorizonsBloodrage::isValidPersonalIncrement(personalBloodrageIncrement))
			throw std::runtime_error("Invalid saved personal Bloodrage increment");
		h & battleStartMaximumAggregateHP;
		if(!h.saving && battleStartMaximumAggregateHP < 0)
			throw std::runtime_error("Invalid saved Elemental Rebirth battle-start HP basis");
		h & rebirthOriginalAggregateHP;
		if(!h.saving && rebirthOriginalAggregateHP < 0)
			throw std::runtime_error("Invalid saved Rebirth output original HP");
		h & forestAmbush;
		h & sylvanAmbush;
		h & confusionState;
		h & dreadCavalryState;
		h & aerialRetaliationRound;
		if(aerialRetaliationRound < -1)
			throw std::runtime_error("Invalid saved Aerial Supremacy round marker");
		serializeOverwatchState(h);
		int32_t restoredRound = frozenLastAppliedRound();
		h & restoredRound;
		if(!h.saving)
			restoreFrozenApplicationRound(restoredRound);
		h & veteranCohesionEarned;
		h & moraleExtraActivation;
		if(!h.saving) validateMoraleActivationSerialization(h);
		h & heroicSpiritRetaliation;
		h & heroicSpiritMoralePending;
		if(heroicSpiritMoralePending && !heroicSpiritRetaliation)
			throw std::runtime_error("Invalid saved pending Heroic Spirit receipt");
		h & veteranPhysicalDamageSinceActivation;
		if(!h.saving)
			validateVeteranDamageHistorySerialization();
		h & petrifyingBloodRound;
		if(petrifyingBloodRound < -1)
			throw std::runtime_error("Invalid saved Petrifying Blood round receipt");
		h & demonicGateOpened;
		h & physicalPoisonBaseDamage;
		h & physicalPoisonActivationsRemaining;
		h & physicalPoisonSourceStackId;
		h & physicalPoisonSpellSide;
		h & equipmentPoison;
		h & physicalPoisonDescriptor;
		h & ordinarySpecialtyLastRound;
		if(ordinarySpecialtyLastRound < -1)
			throw std::runtime_error("Invalid ordinary specialty round state");
		h & tentRiders;
		h & cartIgnition;
		h & cleaveUsedThisActivation;
		if(h.version >= ESerializationVersion::NEW_HORIZONS_UNIFIED_ACTIVATION)
		{
			h & movedDefendStance;
			h & movedThisActivation;
		}
		else if(!h.saving)
		{
			movedDefendStance = false;
			movedThisActivation = false;
		}
		if(h.version >= ESerializationVersion::NEW_HORIZONS_OPPORTUNITY_ATTACK)
			h & opportunityAttacksUsed;
		else if(!h.saving)
			opportunityAttacksUsed = 0;
		if(!h.saving && opportunityAttacksUsed < 0)
			throw std::runtime_error("Invalid saved opportunity attacks counter");
		if(h.version >= ESerializationVersion::NEW_HORIZONS_HAZARDOUS_BEASTS)
			h & caudalAutotomyActivationSerial;
		else if(h.saving && caudalAutotomyActivationSerial >= 0)
			throw std::runtime_error("Cannot write a shed Caudal Autotomy tail to an older format");
		else if(!h.saving)
			caudalAutotomyActivationSerial = -1;
		if(!h.saving && caudalAutotomyActivationSerial < -1)
			throw std::runtime_error("Invalid saved Caudal Autotomy activation");
		if(!h.saving && movedDefendStance && !defended())
			throw std::runtime_error("Invalid saved basic Defend stance without Defending state");
		if(!h.saving) battle::validatePhysicalPoisonSerialization(*this);
	}

private:
	void onBattleFormChanged() override;
	const BattleInfo * battle = nullptr; //do not serialize
	UnitQueryTerrain queryTerrain; // immutable query-only input, NOT serialized
};

/// Returns effective creature-native bonuses evaluated in a detached, read-only stack context.
/// The source stack supplies rank and battle/army context when available; fallbackArmy supports
/// hypothetical units without a concrete source stack.
DLL_LINKAGE TConstBonusListPtr getBattleFormNativeBonuses(
	const battle::CUnitState & formState,
	const CStack * sourceStack,
	const CArmedInstance * fallbackArmy,
	const CSelector & selector,
	bool unstacked = false);

/// True for a creature-owned native bonus whose source identity is that creature.
DLL_LINKAGE bool isBattleFormNativeBonus(const Bonus * bonus, CreatureID creature);
