/*
 * PacksForClient.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../battle/HeroCommand.h"
#include "../bonuses/BonusSerializationContext.h"
#include "../pathfinder/NewHorizonsLighthouse.h"
#include "../entities/artifact/HeroOutfits.h"
#include "../entities/hero/HeroChoices.h"
#include "../entities/hero/NewHorizonsMasteryRules.h"
#include "../entities/hero/NewHorizonsCommandOffer.h"
#include "../entities/hero/NewHorizonsLegendaryReputation.h"
#include "../entities/hero/NewHorizonsPerkState.h"
#include "../entities/hero/NewHorizonsFourOfferProgression.h"
#include "../entities/creature/NewHorizonsRecruitmentTraining.h"

#include "ArtifactLocation.h"
#include "Component.h"
#include "EInfoWindowMode.h"
#include "EOpenWindowMode.h"
#include "EntityChanges.h"
#include "NetPacksBase.h"
#include "ObjProperty.h"

#include "../ResourceSet.h"
#include "../pathfinder/NewHorizonsProtectedMobility.h"
#include "../mapObjects/MerchantReservation.h"
#include "../mapObjects/NewHorizonsMagnateIncome.h"
#include "../TurnTimerInfo.h"
#include "../bonuses/Bonus.h"
#include "../gameState/EVictoryLossCheckResult.h"
#include "../gameState/NewHorizonsAstrology.h"
#include "../gameState/RumorState.h"
#include "../gameState/QuestInfo.h"
#include "../gameState/ScenarioEventJournalEntry.h"
#include "../gameState/TavernSlot.h"
#include "../gameState/GameStatistics.h"
#include "../int3.h"
#include "../mapObjects/army/CSimpleArmy.h"
#include "../spells/ViewSpellInt.h"

#include <vcmi/scripting/ApiTags.h>

#include <stdexcept>
#include <algorithm>

class CClient;
class CGameHandler;

class CGameState;
class CArtifact;
class CGObjectInstance;
class CArtifactInstance;
struct StackLocation;
struct ArtSlotInfo;
struct QuestInfo;
class IBattleState;
class BattleInfo;

// This one teleport-specific, but has to be available everywhere in callbacks and netpacks
// For now it's will be there till teleports code refactored and moved into own file
using TTeleportExitsList = std::vector<std::pair<ObjectInstanceID, int3>>;

using FowTilesType = std::set<int3>;

/***********************************************************************************************************/
struct DLL_LINKAGE PackageApplied : public CPackForClient
{
	PackageApplied() = default;
	PackageApplied(PlayerColor player, uint32_t requestID, uint16_t packType, bool result)
		: player(player)
		, requestID(requestID)
		, packType(packType)
		, result(result)
	{
	}

	void visitTyped(ICPackVisitor & visitor) override;

	/// ID of player that sent this package
	PlayerColor player;
	/// request ID, as provided by player
	uint32_t requestID = 0;
	/// type id of applied package
	uint16_t packType = 0;
	/// If false, then pack failed to apply, for example - illegal request
	bool result = false;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & requestID;
		h & packType;
		h & result;
	}
};

struct DLL_LINKAGE QueryResolved : public CPackForClient
{
	QueryResolved() = default;
	explicit QueryResolved(QueryID queryID)
		: queryID(queryID)
	{
	}

	void visitTyped(ICPackVisitor & visitor) override;

	QueryID queryID = QueryID::NONE;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
	}
};

struct DLL_LINKAGE PackageReceived : public CPackForClient
{
	PackageReceived() = default;
	PackageReceived(PlayerColor player, uint32_t requestID, uint16_t packType)
		: player(player)
		, requestID(requestID)
		, packType(packType)
	{
	}

	void visitTyped(ICPackVisitor & visitor) override;

	/// ID of player that sent this package
	PlayerColor player;
	/// request ID, as provided by player
	uint32_t requestID;
	/// type id of applied package
	uint16_t packType;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & requestID;
		h & packType;
	}
};

struct DLL_LINKAGE SystemMessage : public CPackForClient
{
	explicit SystemMessage(MetaString Text)
		: text(std::move(Text))
	{
	}
	SystemMessage() = default;

	void visitTyped(ICPackVisitor & visitor) override;

	MetaString text;

	template <typename Handler> void serialize(Handler & h)
	{
		h & text;
	}
};

struct DLL_LINKAGE PlayerBlocked : public CPackForClient
{
	enum EReason { UPCOMING_BATTLE, ONGOING_MOVEMENT };
	enum EMode { BLOCKADE_STARTED, BLOCKADE_ENDED };

	EReason reason = UPCOMING_BATTLE;
	EMode startOrEnd = BLOCKADE_STARTED;
	PlayerColor player;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & reason;
		h & startOrEnd;
		h & player;
	}
};

struct DLL_LINKAGE PlayerCheated : public CPackForClient
{
	PlayerColor player;
	bool localOnlyCheat = false;
	std::optional<bool> leadershipBypass;

	bool losingCheatCode = false;
	bool winningCheatCode = false;
	ColorScheme colorScheme = ColorScheme::KEEP;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & localOnlyCheat;
		h & losingCheatCode;
		h & winningCheatCode;
		h & colorScheme;
		h & leadershipBypass;
	}
};

struct DLL_LINKAGE TurnTimeUpdate : public CPackForClient
{
	PlayerColor player;
	TurnTimerInfo turnTimer;

	void visitTyped(ICPackVisitor & visitor) override;
		
	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & turnTimer;
	}
};

struct DLL_LINKAGE PlayerStartsTurn : public Query
{
	PlayerColor player;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & player;
	}
};

struct DLL_LINKAGE DaysWithoutTown : public CPackForClient
{
	PlayerColor player;
	std::optional<int32_t> daysWithoutCastle;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & daysWithoutCastle;
	}
};

struct DLL_LINKAGE EntitiesChanged : public CPackForClient, public scripting::ApiSharedPointer<EntitiesChanged>
{
	std::vector<EntityChanges> changes;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & changes;
	}
};

struct DLL_LINKAGE SetResources : public CPackForClient, public scripting::ApiSharedPointer<SetResources>
{
	void visitTyped(ICPackVisitor & visitor) override;

	ChangeValueMode mode = ChangeValueMode::ABSOLUTE;
	PlayerColor player;
	ResourceSet res; //res[resid] => res amount

	template <typename Handler> void serialize(Handler & h)
	{
		h & mode;
		h & player;
		h & res;
	}
};

struct DLL_LINKAGE SetPrimarySkill : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	ChangeValueMode mode = ChangeValueMode::RELATIVE;
	ObjectInstanceID id;
	PrimarySkill which = PrimarySkill::ATTACK;
	si64 val = 0;

	template <typename Handler> void serialize(Handler & h)
	{
		h & mode;
		h & id;
		h & which;
		h & val;
	}
};

struct DLL_LINKAGE SetHeroExperience : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	ChangeValueMode mode = ChangeValueMode::RELATIVE;
	ObjectInstanceID id;
	si64 val = 0;

	template <typename Handler> void serialize(Handler & h)
	{
		h & mode;
		h & id;
		h & val;
	}
};

struct DLL_LINKAGE GiveStackExperience : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	ObjectInstanceID id;
	std::map<SlotID, si64> val;

	template <typename Handler> void serialize(Handler & h)
	{
		h & id;
		h & val;
	}
};

struct DLL_LINKAGE SetSecSkill : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	ChangeValueMode mode = ChangeValueMode::RELATIVE;
	ObjectInstanceID id;
	SecondarySkill which;
	ui16 val = 0;

	template <typename Handler> void serialize(Handler & h)
	{
		h & mode;
		h & id;
		h & which;
		h & val;
	}
};

struct DLL_LINKAGE HeroVisitCastle : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	bool startVisit = false;
	ObjectInstanceID tid;
	ObjectInstanceID hid;

	bool start() const //if hero is entering castle (if false - leaving)
	{
		return startVisit;
	}

	bool leave() const //if hero is entering castle (if false - leaving)
	{
		return !startVisit;
	}

	template <typename Handler> void serialize(Handler & h)
	{
		h & startVisit;
		h & tid;
		h & hid;
	}
};

struct DLL_LINKAGE ChangeSpells : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	ui8 learn = 1; //1 - gives spell, 0 - takes
	ObjectInstanceID hid;
	std::set<SpellID> spells;
	bool eagleEyeBonus = false;
	TResource learningGoldReward = 0;

	template <typename Handler> void serialize(Handler & h)
	{
		h & learn;
		h & hid;
		h & spells;
		h & eagleEyeBonus;
		h & learningGoldReward;
		if(learningGoldReward < 0)
			throw std::runtime_error("Invalid Wise Benefactor learning reward");
	}
};

struct DLL_LINKAGE SetResearchedSpells : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	ui8 level = 0;
	ObjectInstanceID tid;
	std::vector<SpellID> spells;
	bool accepted;

	template <typename Handler> void serialize(Handler & h)
	{
		h & level;
		h & tid;
		h & spells;
		h & accepted;
	}
};

struct DLL_LINKAGE SetMana : public CPackForClient
{
	enum class Operation : uint8_t
	{
		LEGACY,
		SET_NORMAL,
		RESTORE_NORMAL,
		SPEND,
		GRANT_BUFFER,
		RESTORE_SNAPSHOT,
		REFUND_HERO_LUCK,
		RESTORE_NORMAL_MANA_LEECHES
	};

	void visitTyped(ICPackVisitor & visitor) override;

	SetMana() = default;
	SetMana(ObjectInstanceID hid, si32 val, ChangeValueMode mode)
		: hid(hid)
		, val(val)
		, mode(mode)
	{}
	SetMana(ObjectInstanceID hid, Operation operation, int64_t amount, int32_t bufferAmount = 0)
		: hid(hid)
	{
		setOperation(operation, amount, bufferAmount);
	}

	void setOperation(Operation value, int64_t operationAmount, int32_t operationBufferAmount = 0,
		int32_t operationTemporaryBufferAmount = 0)
	{
		operation = value;
		amount = operationAmount;
		bufferAmount = operationBufferAmount;
		temporaryBufferAmount = operationTemporaryBufferAmount;
		mode = ChangeValueMode::RELATIVE;
		val = 0;
		switch(operation)
		{
			case Operation::SET_NORMAL:
				mode = ChangeValueMode::ABSOLUTE;
				val = static_cast<si32>(std::clamp<int64_t>(amount, 0, std::numeric_limits<si32>::max()));
				break;
			case Operation::RESTORE_NORMAL:
			case Operation::RESTORE_NORMAL_MANA_LEECHES:
				val = static_cast<si32>(std::clamp<int64_t>(amount, 0, std::numeric_limits<si32>::max()));
				break;
			case Operation::SPEND:
				val = static_cast<si32>(-std::clamp<int64_t>(amount, 0, std::numeric_limits<si32>::max()));
				break;
			case Operation::GRANT_BUFFER:
				val = static_cast<si32>(std::clamp<int64_t>(amount, 0, std::numeric_limits<si32>::max()));
				break;
			case Operation::RESTORE_SNAPSHOT:
				mode = ChangeValueMode::ABSOLUTE;
				val = static_cast<si32>(std::clamp<int64_t>(amount, 0, std::numeric_limits<si32>::max()));
				break;
			case Operation::LEGACY:
			case Operation::REFUND_HERO_LUCK:
				break;
		}
		validateOperationPayload();
	}

	void validateOperationPayload() const
	{
		if(operation < Operation::LEGACY || operation > Operation::RESTORE_NORMAL_MANA_LEECHES
			|| amount < 0 || bufferAmount < 0 || temporaryBufferAmount < 0)
			throw std::runtime_error("Invalid Spell Point mutation payload");
		if((operation == Operation::LEGACY && amount != 0)
			|| (operation != Operation::RESTORE_SNAPSHOT && operation != Operation::REFUND_HERO_LUCK && bufferAmount != 0)
			|| (operation != Operation::REFUND_HERO_LUCK && temporaryBufferAmount != 0))
			throw std::runtime_error("Invalid Buffer payload for Spell Point mutation");
		if((operation == Operation::SET_NORMAL || operation == Operation::RESTORE_NORMAL_MANA_LEECHES || operation == Operation::RESTORE_NORMAL
			|| operation == Operation::GRANT_BUFFER || operation == Operation::RESTORE_SNAPSHOT
			|| operation == Operation::REFUND_HERO_LUCK)
			&& amount > std::numeric_limits<int32_t>::max())
			throw std::runtime_error("Spell Point mutation exceeds a pool's representable range");
	}

	ObjectInstanceID hid;
	si32 val = 0;
	ChangeValueMode mode = ChangeValueMode::RELATIVE;
	Operation operation = Operation::LEGACY;
	int64_t amount = 0;
	int32_t bufferAmount = 0;
	/// For REFUND_HERO_LUCK, bufferAmount is permanent Buffer only. Temporary
	/// Buffer is distinct so its battle-end expiry provenance is restored too.
	int32_t temporaryBufferAmount = 0;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && operation == Operation::RESTORE_NORMAL_MANA_LEECHES)
		{
			validateOperationPayload();
		}
		if(h.saving && operation == Operation::REFUND_HERO_LUCK)
		{
			validateOperationPayload();
		}
		h & val;
		h & hid;
		h & mode;
		validateOperationPayload();
		h & operation;
		h & amount;
		h & bufferAmount;
		if(!h.saving && (operation < Operation::LEGACY || operation > Operation::RESTORE_NORMAL_MANA_LEECHES))
			throw std::runtime_error("Invalid Spell Point mutation operation");
		h & temporaryBufferAmount;
		validateOperationPayload();
	}
};

struct DLL_LINKAGE SetMovePoints : public CPackForClient
{
	SetMovePoints() = default;
	SetMovePoints(ObjectInstanceID hid, si32 val)
		: hid(hid)
		, val(val)
	{}

	ObjectInstanceID hid;
	si32 val = 0;
	/// Present only for an atomic, positive Pursuit March recovery and daily-use stamp.
	std::optional<int32_t> pursuitMarchUseDay;
	/// A lowered limit after receiving marched troops; it is not a march of its own.
	bool marchLeftLimit = false;
	/// A refill measured by the hero's daily limit, so that worn items account for their part of it.
	bool dailyLimitRefill = false;

	void validatePursuitMarchShape() const
	{
		if(pursuitMarchUseDay && (!hid.hasValue() || val < 0 || *pursuitMarchUseDay < 0))
			throw std::runtime_error("Invalid Pursuit March Movement packet");
		if(marchLeftLimit && (pursuitMarchUseDay || !hid.hasValue() || val < 0))
			throw std::runtime_error("Invalid march left Movement packet");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validatePursuitMarchShape();
		}
		h & val;
		h & hid;
		h & pursuitMarchUseDay;
		h & marchLeftLimit;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_ITEM_MOVEMENT))
			h & dailyLimitRefill;
		else if(!h.saving)
			dailyLimitRefill = false;
		if(!h.saving)
			validatePursuitMarchShape();
	}
};

struct DLL_LINKAGE FoWChange : public CPackForClient
{
	FowTilesType tiles;
	PlayerColor player;
	ETileVisibility mode;
	bool waitForDialogs = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & tiles;
		h & player;
		h & mode;
		h & waitForDialogs;
	}
};

struct DLL_LINKAGE SetAvailableHero : public CPackForClient
{
	SetAvailableHero()
	{
		army.clearSlots();
	}

	TavernHeroSlot slotID;
	TavernSlotRole roleID;
	PlayerColor player;
	HeroTypeID hid; //HeroTypeID::NONE if no hero
	CSimpleArmy army;
	bool replenishPoints;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & slotID;
		h & roleID;
		h & player;
		h & hid;
		h & army;
		h & replenishPoints;
	}
};

struct DLL_LINKAGE GiveBonus : public CPackForClient
{
	using VariantType = VariantIdentifier<ObjectInstanceID, PlayerColor, BattleID>;
	enum class ETarget : int8_t
	{
		OBJECT,
		PLAYER,
		BATTLE,
		HERO_COMMANDER
	};

	explicit GiveBonus(ETarget Who = ETarget::OBJECT)
		:who(Who)
	{
	}

	GiveBonus(ETarget who, const VariantType & id, const Bonus & bonus)
		: who(who)
		, id(id)
		, bonus(bonus)
	{
	}

	ETarget who = ETarget::OBJECT;
	VariantType id;
	Bonus bonus;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & bonus;
		h & id;
		h & who;
		assert(id.getNum() != -1);
	}
};

struct DLL_LINKAGE ChangeObjPos : public CPackForClient
{
	/// Object to move
	ObjectInstanceID objid;
	/// New position of visitable tile of an object
	int3 nPos;
	/// Player that initiated this action, if any
	PlayerColor initiator;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & objid;
		h & nPos;
		h & initiator;
	}
};

struct DLL_LINKAGE PlayerEndsTurn : public CPackForClient
{
	PlayerColor player;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
	}
};

struct DLL_LINKAGE PlayerEndsGame : public CPackForClient
{
	PlayerColor player;
	EVictoryLossCheckResult victoryLossCheckResult;
	StatisticDataSet statistic;
	bool silentEnd = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & victoryLossCheckResult;
		h & statistic;
		h & silentEnd;
	}
};

struct DLL_LINKAGE RemoveBonus : public CPackForClient
{
	explicit RemoveBonus(GiveBonus::ETarget Who = GiveBonus::ETarget::OBJECT)
		:who(Who)
	{
	}

	GiveBonus::ETarget who; //who receives bonus
	VariantIdentifier<HeroTypeID, PlayerColor, BattleID, ObjectInstanceID> whoID;

	//vars to identify bonus: its source
	BonusSource source;
	BonusSourceID id; //source id

	//used locally: copy of removed bonus
	Bonus bonus;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & source;
		h & id;
		h & who;
		h & whoID;
	}
};

struct DLL_LINKAGE SetCommanderProperty : public CPackForClient
{
	enum ECommanderProperty { ALIVE, BONUS, SECONDARY_SKILL, EXPERIENCE, SPECIAL_SKILL };

	ObjectInstanceID heroid;

	ECommanderProperty which = ALIVE;
	TExpType amount = 0; //0 for dead, >0 for alive
	si32 additionalInfo = 0; //for secondary skills choice
	Bonus accumulatedBonus;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & heroid;
		h & which;
		h & amount;
		h & additionalInfo;
		h & accumulatedBonus;
	}
};

struct DLL_LINKAGE AddQuest : public CPackForClient
{
	PlayerColor player;
	QuestInfo quest;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & quest;
	}
};

struct DLL_LINKAGE ChangeFormation : public CPackForClient
{
	ObjectInstanceID hid;
	EArmyFormation formation{};

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & hid;
		h & formation;
	}
};

struct DLL_LINKAGE ChangeTactics : public CPackForClient
{
	ObjectInstanceID hid;
	bool enabled = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & hid;
		h & enabled;
	}
};

struct DLL_LINKAGE ChangeOpeningStance : public CPackForClient
{
	ObjectInstanceID hid;
	HeroCommand stance{};

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & hid;
		h & stance;
	}
};

struct DLL_LINKAGE ChangeTownName : public CPackForClient
{
	ObjectInstanceID tid;
	std::string name;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & tid;
		h & name;
	}
};

struct DLL_LINKAGE RemoveObject : public CPackForClient
{
	RemoveObject() = default;
	RemoveObject(const ObjectInstanceID & objectID, const PlayerColor & initiator)
		: objectID(objectID)
		, initiator(initiator)
	{
	}

	void visitTyped(ICPackVisitor & visitor) override;

	/// ID of removed object
	ObjectInstanceID objectID;

	/// Player that initiated this action, if any
	PlayerColor initiator;

	template <typename Handler> void serialize(Handler & h)
	{
		h & objectID;
		h & initiator;
	}
};

struct DLL_LINKAGE TryMoveHero : public CPackForClient
{
	enum EResult
	{
		FAILED,
		SUCCESS,
		TELEPORTATION,
		BLOCKING_VISIT,
		EMBARK,
		DISEMBARK
	};

	/// ID of moved hero
	ObjectInstanceID id;
	/// Movement points that hero will have after movement
	ui32 movePoints = 0;
	/// Result of movement attempt. FAILED should generally never happen unless client requested invalid operation
	EResult result = FAILED;
	/// Hero anchor position from which hero moves
	int3 start;
	/// Hero anchor position to which hero moves
	int3 end;
	/// Tiles that were revealed by this move
	FowTilesType fowRevealed;
	/// If hero moves on guarded tile, this field will be set to visitable pos of attacked wandering monster
	int3 attackedFrom;
	std::optional<newHorizonsLighthouse::DepartureReceipt> lighthouseDeparture;
	std::optional<newHorizonsProtectedMobility::FlightReceipt> protectedFlight;
	void validateProtectedFlightSerialization() const
	{
		if(!protectedFlight)
			return;
		protectedFlight->validate();
		if(result != SUCCESS || !id.hasValue() || id.getNum() < 0
			|| start == end || start.z != end.z || !start.areNeighbours(end))
			throw std::runtime_error("Invalid or unsupported protected flight movement packet");
	}

	void validateLighthouseDeparture() const
	{
		if(!lighthouseDeparture)
			return;
		lighthouseDeparture->validate();
		const int64_t dx = static_cast<int64_t>(end.x) - start.x;
		const int64_t dy = static_cast<int64_t>(end.y) - start.y;
		if(!id.hasValue() || result != EMBARK || start == end || start.z != end.z
			|| dx < -1 || dx > 1 || dy < -1 || dy > 1)
			throw std::runtime_error("Lighthouse receipt requires an identified one-step embark");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	bool stopMovement() const
	{
		return result != SUCCESS && result != EMBARK && result != DISEMBARK && result != TELEPORTATION;
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateProtectedFlightSerialization();
		}
		if(h.saving && lighthouseDeparture)
		{
			validateLighthouseDeparture();
		}
		h & id;
		h & result;
		h & start;
		h & end;
		h & movePoints;
		h & fowRevealed;
		h & attackedFrom;
		h & lighthouseDeparture;
		if(!h.saving)
			validateLighthouseDeparture();
		h & protectedFlight;
		if(!h.saving)
			validateProtectedFlightSerialization();

		std::string fow;
		for (const auto & tile : fowRevealed)
			fow += tile.toString() + ", ";

		logGlobal->trace("OI %d, mp %d, res %d, start %s, end %s, attack %s, fow %s", id.getNum(), movePoints, static_cast<int>(result), start.toString(), end.toString(), attackedFrom.toString(), fow);
	}
};

struct DLL_LINKAGE NewStructures : public CPackForClient
{
	ObjectInstanceID tid;
	std::set<BuildingID> bid;
	si16 built = 0;
	std::optional<AstrologyWeek> nextAstrologyWeek;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & tid;
		h & bid;
		h & built;
		h & nextAstrologyWeek;
	}
};

struct DLL_LINKAGE RazeStructures : public CPackForClient
{
	ObjectInstanceID tid;
	std::set<BuildingID> bid;
	si16 destroyed = 0;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & tid;
		h & bid;
		h & destroyed;
	}
};

struct DLL_LINKAGE SetAvailableCreatures : public CPackForClient
{
	struct DLL_LINKAGE RecruitersContactsReceipt
	{
		ObjectInstanceID hero = ObjectInstanceID::NONE;
		int32_t week = -1;
		uint32_t row = 0;
		uint32_t amount = 0;
		template <typename Handler> void serialize(Handler & h)
		{
			h & hero;
			h & week;
			h & row;
			h & amount;
		}
	};
	ObjectInstanceID tid;
	std::vector<std::pair<ui32, std::vector<CreatureID> > > creatures;
	std::optional<RecruitersContactsReceipt> recruitersContacts;

	void validateRecruitersContactsSerialization() const
	{
		if(!recruitersContacts)
			return;
		const auto & receipt = *recruitersContacts;
		if(!tid.hasValue() || !receipt.hero.hasValue() || receipt.hero == tid || receipt.week < 0
			|| receipt.amount == 0 || receipt.amount > static_cast<uint32_t>(std::numeric_limits<int32_t>::max())
			|| receipt.row >= creatures.size() || creatures[receipt.row].first != receipt.amount
			|| creatures[receipt.row].second.empty())
			throw std::runtime_error("Invalid New Horizons Recruiter's Contacts stock receipt");
		for(const auto creature : creatures[receipt.row].second)
			if(!creature.hasValue())
				throw std::runtime_error("Invalid New Horizons Recruiter's Contacts creature alternatives");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			validateRecruitersContactsSerialization();
		h & tid;
		h & creatures;
		h & recruitersContacts;
		if(!h.saving)
			validateRecruitersContactsSerialization();
	}
};

struct DLL_LINKAGE SetHeroesInTown : public CPackForClient
{
	ObjectInstanceID tid; //id of town
	ObjectInstanceID visiting; //id of visiting hero
	ObjectInstanceID garrison; //id of hero in garrison

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & tid;
		h & visiting;
		h & garrison;
	}
};

struct DLL_LINKAGE HeroRecruited : public CPackForClient
{
	HeroTypeID hid; //subID of hero
	ObjectInstanceID tid;
	ObjectInstanceID boatId;
	int3 tile;
	PlayerColor player;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & hid;
		h & tid;
		h & boatId;
		h & tile;
		h & player;
	}
};

struct DLL_LINKAGE GiveHero : public CPackForClient
{
	ObjectInstanceID id; //object id
	ObjectInstanceID boatId;
	PlayerColor player;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & id;
		h & boatId;
		h & player;
	}
};

struct DLL_LINKAGE OpenWindow : public Query
{
	EOpenWindowMode window;
	ObjectInstanceID object;
	ObjectInstanceID visitor;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & window;
		h & object;
		h & visitor;
	}
};

struct DLL_LINKAGE NewObject : public CPackForClient
{
	/// Object ID to create
	std::shared_ptr<CGObjectInstance> newObject;
	/// Which player initiated creation of this object
	PlayerColor initiator;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & newObject;
		h & initiator;
	}
};

struct DLL_LINKAGE SetAvailableArtifacts : public CPackForClient
{
	//two variants: id < 0: set artifact pool for Artifact Merchants in towns; id >= 0: set pool for adv. map Black Market (id is the id of Black Market instance then)
	ObjectInstanceID id;
	std::vector<ArtifactID> arts;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & id;
		h & arts;
	}
};

/// The slot that the Artifact Merchant of a town keeps this week, at the weekly choice and when its item is sold.
struct DLL_LINKAGE SetMerchantReservation : public CPackForClient
{
	ObjectInstanceID town;
	MerchantReservation reservation;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & town;
		h & reservation;
	}
};

struct DLL_LINKAGE SetHouseOfWisdomScrolls : public CPackForClient
{
	ObjectInstanceID townId;
	std::vector<SpellID> scrolls;
	/// The calendar month of a monthly refresh; -1 for a purchase or another stock change.
	int32_t refreshMonth = -1;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & townId;
		h & scrolls;
		h & refreshMonth;
	}
};

/// Authoritative per-town New Horizons Adventure Spell unlock state. The
/// saved magic rules resolve this Guild tier to its canonical spell identity.
struct DLL_LINKAGE SetNewHorizonsAdventureSpellUnlock : public CPackForClient
{
	ObjectInstanceID townId;
	int32_t guildLevel = 0;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & townId;
		h & guildLevel;
	}
};

struct DLL_LINKAGE CGarrisonOperationPack : CPackForClient
{
};

/// Direct recruitment publishes count and provenance as one validated change.
struct DLL_LINKAGE RecruitTrainedStack : CGarrisonOperationPack
{
	newHorizonsTraining::StackChange change;
	void visitTyped(ICPackVisitor & visitor) override;
	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			change.validate();
		}
		h & change;
		change.validate();
	}
};

struct DLL_LINKAGE ChangeStackCount : CGarrisonOperationPack
{
	ObjectInstanceID army;
	SlotID slot;
	TQuantity count;
	ChangeValueMode mode = ChangeValueMode::RELATIVE;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & army;
		h & slot;
		h & count;
		h & mode;
	}
};

struct DLL_LINKAGE SetStackType : CGarrisonOperationPack
{
	ObjectInstanceID army;
	SlotID slot;
	CreatureID type;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & army;
		h & slot;
		h & type;
	}
};

struct DLL_LINKAGE EraseStack : CGarrisonOperationPack
{
	ObjectInstanceID army;
	SlotID slot;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & army;
		h & slot;
	}
};

struct DLL_LINKAGE SwapStacks : CGarrisonOperationPack
{
	ObjectInstanceID srcArmy;
	ObjectInstanceID dstArmy;
	SlotID srcSlot;
	SlotID dstSlot;

	std::optional<newHorizonsDiplomacy::LegendaryAdmission> legendaryAdmission;

	void validateLegendaryAdmission() const
	{
		if(!legendaryAdmission) return;
		legendaryAdmission->validate();
		const auto & receipt = *legendaryAdmission;
		if(!((srcArmy == receipt.source && srcSlot == receipt.sourceSlot && dstArmy == receipt.hero)
				|| (dstArmy == receipt.source && dstSlot == receipt.sourceSlot && srcArmy == receipt.hero)))
			throw std::runtime_error("Legendary Reputation receipt has mismatched transaction endpoints");
	}

	/// Accepted neutral admission: only the incoming moved portion gets origin.
	ObjectInstanceID diplomacyRecruiter = ObjectInstanceID::NONE;
	void visitTyped(ICPackVisitor & visitor) override;
	template <typename Handler> void validateMercenarySerialization(Handler & h) const
	{
		if(diplomacyRecruiter.getNum() < -1 || (diplomacyRecruiter.hasValue()
			&& diplomacyRecruiter != srcArmy && diplomacyRecruiter != dstArmy))
			throw std::runtime_error("Invalid Diplomacy admission packet origin");
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateLegendaryAdmission();
			if(legendaryAdmission)
			{
				legendaryAdmission->validate();
			}
		}
		if(h.saving) validateMercenarySerialization(h);
		h & srcArmy;
		h & dstArmy;
		h & srcSlot;
		h & dstSlot;
		h & legendaryAdmission;
		if(!h.saving)
			validateLegendaryAdmission();
		h & diplomacyRecruiter;
		if(!h.saving) validateMercenarySerialization(h);
	}
};

struct DLL_LINKAGE InsertNewStack : CGarrisonOperationPack
{
	ObjectInstanceID army;
	SlotID slot;
	CreatureID type;
	TQuantity count = 0;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & army;
		h & slot;
		h & type;
		h & count;
	}
};

///moves creatures from src stack to dst slot, may be used for merging/splittint/moving stacks
struct DLL_LINKAGE RebalanceStacks : CGarrisonOperationPack
{
	ObjectInstanceID srcArmy;
	ObjectInstanceID dstArmy;
	SlotID srcSlot;
	SlotID dstSlot;

	TQuantity count;

	std::optional<newHorizonsDiplomacy::LegendaryAdmission> legendaryAdmission;

	void validateLegendaryAdmission() const
	{
		if(!legendaryAdmission) return;
		legendaryAdmission->validate();
		const auto & receipt = *legendaryAdmission;
		if(srcArmy != receipt.source || srcSlot != receipt.sourceSlot || dstArmy != receipt.hero || count <= 0)
			throw std::runtime_error("Legendary Reputation receipt has mismatched transaction endpoints");
	}

	/// Accepted neutral admission: only the incoming moved portion gets origin.
	ObjectInstanceID diplomacyRecruiter = ObjectInstanceID::NONE;
	void visitTyped(ICPackVisitor & visitor) override;
	template <typename Handler> void validateMercenarySerialization(Handler & h) const
	{
		if(diplomacyRecruiter.getNum() < -1 || (diplomacyRecruiter.hasValue()
			&& diplomacyRecruiter != srcArmy && diplomacyRecruiter != dstArmy))
			throw std::runtime_error("Invalid Diplomacy admission packet origin");
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateLegendaryAdmission();
			if(legendaryAdmission)
			{
				legendaryAdmission->validate();
			}
		}
		if(h.saving) validateMercenarySerialization(h);
		h & srcArmy;
		h & dstArmy;
		h & srcSlot;
		h & dstSlot;
		h & count;
		h & legendaryAdmission;
		if(!h.saving)
			validateLegendaryAdmission();
		h & diplomacyRecruiter;
		if(!h.saving) validateMercenarySerialization(h);
	}
};

struct DLL_LINKAGE BulkRebalanceStacks : CGarrisonOperationPack
{
	std::vector<RebalanceStacks> moves;

	std::optional<newHorizonsDiplomacy::LegendaryAdmission> legendaryAdmission;

	void validateLegendaryAdmission() const
	{
		for(const auto & move : moves)
			if(move.legendaryAdmission)
				throw std::runtime_error("Nested Legendary Reputation receipt");
		if(!legendaryAdmission) return;
		legendaryAdmission->validate();
		const auto & receipt = *legendaryAdmission;
		if(!std::ranges::any_of(moves, [&receipt](const auto & move)
			{
				return move.srcArmy == receipt.source && move.dstArmy == receipt.hero && move.count > 0;
			}))
			throw std::runtime_error("Legendary Reputation receipt has mismatched transaction endpoints");
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler>
	void serialize(Handler & h)
	{
		if(h.saving)
		{
			validateLegendaryAdmission();
			if(legendaryAdmission)
			{
				legendaryAdmission->validate();
			}
			for(const auto & move : moves)
				if(move.legendaryAdmission)
					throw std::runtime_error("Legendary Reputation receipt belongs to the whole bulk admission");
		}
		if(h.saving)
			for(const auto & move : moves) move.validateMercenarySerialization(h);
		h & moves;
		h & legendaryAdmission;
		if(!h.saving)
			validateLegendaryAdmission();
	}
};

struct DLL_LINKAGE CArtifactOperationPack : CPackForClient
{
};

struct DLL_LINKAGE GrowUpArtifact : CArtifactOperationPack
{
	ArtifactInstanceID id;

	GrowUpArtifact() = default;
	GrowUpArtifact(const ArtifactInstanceID & id)
		: id(id)
	{
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & id;
	}
};

struct DLL_LINKAGE PutArtifact : CArtifactOperationPack
{
	PutArtifact() = default;
	explicit PutArtifact(const ArtifactInstanceID & id, const ArtifactLocation & dst, bool askAssemble = true)
		: al(dst), askAssemble(askAssemble), id(id)
	{
	}

	ArtifactLocation al;
	bool askAssemble;
	ArtifactInstanceID id;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & al;
		h & askAssemble;
		h & id;
	}
};

struct DLL_LINKAGE NewArtifact : public CArtifactOperationPack
{
	ObjectInstanceID artHolder;
	ArtifactID artId;
	SpellID spellId;
	ArtifactPosition pos;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & artHolder;
		h & artId;
		h & spellId;
		h & pos;
	}
};

struct DLL_LINKAGE BulkEraseArtifacts : CArtifactOperationPack
{
	ObjectInstanceID artHolder;
	std::vector<ArtifactPosition> posPack;
	std::optional<SlotID> creature;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & artHolder;
		h & posPack;
		h & creature;
	}
};

struct DLL_LINKAGE BulkMoveArtifacts : CArtifactOperationPack
{
	PlayerColor interfaceOwner;
	ObjectInstanceID srcArtHolder;
	ObjectInstanceID dstArtHolder;
	std::optional<SlotID> srcCreature;
	std::optional<SlotID> dstCreature;

	BulkMoveArtifacts()
		: interfaceOwner(PlayerColor::NEUTRAL)
		, srcArtHolder(ObjectInstanceID::NONE)
		, dstArtHolder(ObjectInstanceID::NONE)
		, srcCreature(std::nullopt)
		, dstCreature(std::nullopt)
	{
	}
	BulkMoveArtifacts(const PlayerColor & interfaceOwner, const ObjectInstanceID srcArtHolder, const ObjectInstanceID dstArtHolder, bool swap)
		: interfaceOwner(interfaceOwner)
		, srcArtHolder(srcArtHolder)
		, dstArtHolder(dstArtHolder)
		, srcCreature(std::nullopt)
		, dstCreature(std::nullopt)
	{
	}

	std::vector<MoveArtifactInfo> artsPack0;
	std::vector<MoveArtifactInfo> artsPack1;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & interfaceOwner;
		h & artsPack0;
		h & artsPack1;
		h & srcArtHolder;
		h & dstArtHolder;
		h & srcCreature;
		h & dstCreature;
	}
};

struct DLL_LINKAGE DischargeArtifact : CArtifactOperationPack
{
	ArtifactInstanceID id;
	uint16_t charges;
	std::optional<ArtifactLocation> artLoc;

	DischargeArtifact() = default;
	DischargeArtifact(const ArtifactInstanceID & id, const uint16_t charges)
		: id(id)
		, charges(charges)
	{
	}

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & id;
		h & charges;
		h & artLoc;
	}
};

struct DLL_LINKAGE AssembledArtifact : CArtifactOperationPack
{
	ArtifactLocation al;
	ArtifactID artId;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & al;
		h & artId;
	}
};

struct DLL_LINKAGE DisassembledArtifact : CArtifactOperationPack
{
	ArtifactLocation al;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & al;
	}
};

struct DLL_LINKAGE HeroVisit : public CPackForClient
{
	PlayerColor player;
	ObjectInstanceID heroId;
	ObjectInstanceID objId;

	bool starting; //false -> ending
	/// Captured only for an already-owned town, before capture/visit effects.
	int32_t newHorizonsMagnateOwnedTownVisitWeek = -1;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(newHorizonsMagnateOwnedTownVisitWeek < -1
			|| (newHorizonsMagnateOwnedTownVisitWeek >= 0 && (!starting || heroId.getNum() < 0 || objId.getNum() < 0 || !player.isValidPlayer())))
			throw std::runtime_error("Invalid New Horizons Magnate visit packet");
		h & player;
		h & heroId;
		h & objId;
		h & starting;
		h & newHorizonsMagnateOwnedTownVisitWeek;
		if(newHorizonsMagnateOwnedTownVisitWeek < -1
			|| (newHorizonsMagnateOwnedTownVisitWeek >= 0 && (!starting || heroId.getNum() < 0 || objId.getNum() < 0 || !player.isValidPlayer())))
			throw std::runtime_error("Invalid New Horizons Magnate visit packet");
	}
};

struct DLL_LINKAGE InfoWindow : public CPackForClient, public scripting::ApiSharedPointer<InfoWindow>
{
	EInfoWindowMode type = EInfoWindowMode::MODAL;
	MetaString text;
	std::vector<Component> components;
	PlayerColor player;
	ui16 soundID = 0;
	std::optional<ScenarioEventJournalInfo> journalInfo;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & type;
		h & text;
		h & components;
		h & player;
		h & soundID;
		h & journalInfo;
	}
	InfoWindow() = default;
};

struct DLL_LINKAGE NewTurn : public CPackForClient
{
	void visitTyped(ICPackVisitor & visitor) override;

	ui32 day = 0;
	CreatureID creatureid; //for creature weeks
	EWeekType specialWeek = EWeekType::NORMAL;

	std::vector<SetMovePoints> heroesMovement;
	std::vector<SetMana> heroesMana;
	std::vector<SetAvailableCreatures> availableCreatures;
	std::map<PlayerColor, ResourceSet> playerIncome;
	std::optional<RumorState> newRumor; // only on new weeks
	std::optional<InfoWindow> newWeekNotification; // only on new week
	/// Server-authored weekly picks, keyed by town.  The town keeps the same
	/// picks in its serialized state so the result remains visible after the
	/// NewTurn packet has been applied and after a save/load.
	std::map<ObjectInstanceID, std::vector<GameResID>> newHorizonsMysticPondResults;
	/// Server-authored next Astrology Week.  It becomes the actual special week
	/// at the following week boundary; clients use it only for an owned
	/// Astronomy Tower preview.
	AstrologyWeek nextAstrologyWeek;
	/// Changed per-hero Investor daily-Gold snapshots authored at week start.
	std::map<ObjectInstanceID, int32_t> newHorizonsInvestorDailyGold;
	std::map<ObjectInstanceID, newHorizonsEconomy::MagnateIncome> newHorizonsMagnateTownIncome;

	NewTurn() = default;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			for(const auto & stock : availableCreatures)
			{
				stock.validateRecruitersContactsSerialization();
				if(stock.recruitersContacts)
					throw std::runtime_error("Recruiter's Contacts requires a direct dwelling visit stock grant");
			}
		static constexpr int32_t goldPerInvestorStep = 50;
		static constexpr int32_t maximumInvestorDailyGold = 250;
		if(h.saving)
		{
			for(const auto & [townID, snapshot] : newHorizonsMagnateTownIncome)
			{
				if(townID.getNum() < 0)
					throw std::runtime_error("Invalid New Horizons Magnate beneficiary");
				snapshot.validate();
			}
		}
		if(h.saving)
		{
			for(const auto & entry : newHorizonsInvestorDailyGold)
				if(entry.second < 0 || entry.second > maximumInvestorDailyGold || entry.second % goldPerInvestorStep != 0)
					throw std::runtime_error("Invalid New Horizons Investor daily Gold snapshot");
		}

		h & day;
		h & creatureid;
		h & specialWeek;
		h & heroesMovement;
		h & heroesMana;
		h & availableCreatures;
		h & playerIncome;
		h & newRumor;
		h & newWeekNotification;
		h & newHorizonsMysticPondResults;
		h & nextAstrologyWeek;
		h & newHorizonsInvestorDailyGold;
		for(const auto & entry : newHorizonsInvestorDailyGold)
			if(entry.second < 0 || entry.second > maximumInvestorDailyGold || entry.second % goldPerInvestorStep != 0)
				throw std::runtime_error("Invalid New Horizons Investor daily Gold snapshot");
		h & newHorizonsMagnateTownIncome;
		for(const auto & [townID, snapshot] : newHorizonsMagnateTownIncome)
		{
			if(townID.getNum() < 0)
				throw std::runtime_error("Invalid New Horizons Magnate beneficiary");
			snapshot.validate();
		}
	}
};

struct DLL_LINKAGE SetObjectProperty : public CPackForClient
{
	ObjectInstanceID id;
	ObjProperty what{};

	ObjPropertyID identifier;

	SetObjectProperty() = default;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			validateEstatesProperty();
        validateMercenaryProperty();
		if(h.saving)
			validateArmyInspection(h.hasFeature(Handler::Version::NEW_HORIZONS_INSPECTED_NEUTRAL_ARMIES));
        if(h.saving && what == ObjProperty::NEW_HORIZONS_PROSPECTOR_LAST_WEEK
			&& (identifier != ObjPropertyID(NumericID(identifier.getNum())) || identifier.getNum() < -1))
			throw std::runtime_error("Invalid or unsupported New Horizons Prospector property");
		h & id;
		h & what;
		h & identifier;
		validateEstatesProperty();
        validateMercenaryProperty();
		validateArmyInspection(h.hasFeature(Handler::Version::NEW_HORIZONS_INSPECTED_NEUTRAL_ARMIES));
		if(what == ObjProperty::NEW_HORIZONS_PROSPECTOR_LAST_WEEK
			&& (identifier != ObjPropertyID(NumericID(identifier.getNum())) || identifier.getNum() < -1))
			throw std::runtime_error("Invalid or unsupported New Horizons Prospector property");
	}
private:
	void validateArmyInspection(bool knownFormat) const
	{
		if(what == ObjProperty::NEW_HORIZONS_ARMY_INSPECTED
			&& (!knownFormat || identifier != ObjPropertyID(PlayerColor(identifier.getNum())) || !PlayerColor(identifier.getNum()).isValidPlayer()))
			throw std::runtime_error("Invalid or unsupported neutral army inspection");
	}
	void validateEstatesProperty() const;
    void validateMercenaryProperty() const
    {
        if(what != ObjProperty::NEW_HORIZONS_MINE_MERCENARY_WEEK
            && what != ObjProperty::NEW_HORIZONS_MINE_MERCENARY_PENDING)
            return;
        if(identifier != ObjPropertyID(NumericID(identifier.getNum()))
            || identifier.getNum() < (what == ObjProperty::NEW_HORIZONS_MINE_MERCENARY_WEEK ? -1 : 0))
            throw std::runtime_error("Invalid or unsupported Mercenary Company property");
    }
};

struct DLL_LINKAGE SetQuestHint : public CPackForClient
{
	ObjectInstanceID object;
	MetaString hint;

	SetQuestHint() = default;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & object;
		h & hint;
	}
};

struct DLL_LINKAGE ChangeObjectVisitors : public CPackForClient
{
	enum VisitMode
	{
		VISITOR_ADD_HERO,   // mark hero as one that have visited this object
		VISITOR_ADD_PLAYER, // mark player as one that have visited this object instance
		VISITOR_SCOUTED,    // marks targeted team as having scouted this object
		VISITOR_CLEAR,      // clear all visitors from this object (object reset)
		VISITOR_ADD_HERO_ONLY, // hero-local provenance, without player/team effects
	};
	VisitMode mode = VISITOR_CLEAR; // uses VisitMode enum
	ObjectInstanceID object;
	ObjectInstanceID hero; // recipient; legacy ADD_HERO/ADD_PLAYER also mark its owner

	void visitTyped(ICPackVisitor & visitor) override;

	ChangeObjectVisitors() = default;

	ChangeObjectVisitors(VisitMode mode, const ObjectInstanceID & object, const ObjectInstanceID & heroID = ObjectInstanceID(-1))
		: mode(mode)
		, object(object)
		, hero(heroID)
	{
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && mode == VISITOR_ADD_HERO_ONLY)
		{
			if(object.getNum() < 0 || hero.getNum() < 0)
				throw std::runtime_error("Invalid hero-only visit endpoints");
		}
		h & object;
		h & hero;
		h & mode;
		if(mode == VISITOR_ADD_HERO_ONLY && (object.getNum() < 0 || hero.getNum() < 0))
			throw std::runtime_error("Invalid or unsupported hero-only visit");
	}
};

struct DLL_LINKAGE ChangeArtifactsCostume : public CPackForClient
{
	std::map<ArtifactPosition, ArtifactID> costumeSet;
	uint32_t costumeIdx = 0;
	const PlayerColor player = PlayerColor::NEUTRAL;

	void visitTyped(ICPackVisitor & visitor) override;

	ChangeArtifactsCostume() = default;
	ChangeArtifactsCostume(const PlayerColor & player, const uint32_t costumeIdx)
		: costumeIdx(costumeIdx)
		, player(player)
	{
	}

	template <typename Handler> void serialize(Handler & h)
	{
		h & costumeSet;
		h & costumeIdx;
		h & player;
	}
};

/// Which of the two outfits the hero wears now, and what the other one consists of.
struct DLL_LINKAGE HeroOutfitChanged : public CPackForClient
{
	ObjectInstanceID hero;
	HeroOutfits outfits;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & hero;
		h & outfits;
	}
};

struct DLL_LINKAGE HeroLevelUp : public Query
{
	PlayerColor player;
	ObjectInstanceID heroId;

	PrimarySkill primskill = PrimarySkill::ATTACK;
	std::array<int, GameConstants::PRIMARY_SKILLS> primaryGains{};
	std::vector<SecondarySkill> skills;
	std::vector<newHorizonsHeroes::PerkOfferCandidate> perks;
	int64_t perkOfferSeed = 0;
	newHorizonsHeroes::FourOfferProgressionOffer fourOffers;
	bool artilleryExpertBeforeGain = false;
	bool logisticsExpertBeforeGain = false;
	bool optionalRerollAvailable = false;
	QueryID replacesQueryID = QueryID::NONE;
	int reachedLevel = 0;
	/// Mandatory perk follow-up; unlike an ordinary empty offer, grants no level.
	bool perkOnly = false;
	/// Re-expose a saved, already applied level offer without repeating growth.
	bool restoredOffer = false;
	/// The number from which the offer was drawn; a reroll draws from it as well.
	int32_t offerSeed = 0;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & fourOffers;
		h & perkOnly;
		h & restoredOffer;
		h & optionalRerollAvailable;
		h & replacesQueryID;
		h & reachedLevel;
		h & player;
		h & heroId;
		h & primskill;
		h & skills;
		h & perks;
		h & perkOfferSeed;
		h & primaryGains;
		h & artilleryExpertBeforeGain;
		h & logisticsExpertBeforeGain;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_PENDING_HERO_CHOICES))
			h & offerSeed;
	}
};

/// A level gained while an earlier choice is still open: attributes now, its choice later.
struct DLL_LINKAGE HeroLevelGained : public CPackForClient
{
	ObjectInstanceID hero;
	GainedHeroLevel gained;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		h & hero;
		h & gained;
	}
};

/// Everything about a hero's pending choices that does not carry a new offer.
struct DLL_LINKAGE HeroChoiceUpdate : public CPackForClient
{
	enum class Action : uint8_t
	{
		RESOLVED, ///< the current choice is made and leaves the queue
		POSTPONED, ///< the player closed its window; it does not open by itself again
		ANSWERED, ///< a valid answer waits until the player's battle is over
		OWED_PERKS, ///< replaces the owed perk tiers
		RENUMBERED ///< the current choice gets a number of this game
	};

	ObjectInstanceID hero;
	Action action = Action::RESOLVED;
	QueryID id = QueryID::NONE;
	std::optional<HeroChoiceAnswer> answer;
	std::vector<OwedPerkTier> owedPerks;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		h & hero;
		h & action;
		h & id;
		h & answer;
		h & owedPerks;
	}
};

/// Replicates one server-validated perk selection to every game-state copy.
struct DLL_LINKAGE HeroPerkChosen : public CPackForClient
{
	ObjectInstanceID hero;
	newHorizonsHeroes::PerkSelection selection;

	void visitTyped(ICPackVisitor & visitor) override;

	template<typename Handler> void serialize(Handler & h)
	{
		h & hero;
		h & selection;
	}
};

/// State is applied before a separate HeroMasteryDialog notification is sent.
struct DLL_LINKAGE HeroMasteryOffer : public CPackForClient
{
	newHorizonsHeroes::MasteryOffer offer;
	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h) { h & offer; }
};

struct DLL_LINKAGE HeroMasteryDialog : public Query
{
	newHorizonsHeroes::MasteryOffer offer;
	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & offer;
	}
};

struct DLL_LINKAGE HeroMasteryChosen : public CPackForClient
{
	ObjectInstanceID hero;
	uint64_t sequence = 0;
	int32_t choice = -1;
	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h)
	{
		h & hero;
		newHorizonsHeroes::serializeMasterySequence(h, sequence);
		h & choice;
	}
};

/// Completes one ordinary level event after its Skill/perk choice. No final-level catch-up.
struct DLL_LINKAGE HeroCommandProgression : public CPackForClient
{
	ObjectInstanceID hero;
	uint32_t level = 0;
	int32_t authorityRank = 0;
	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h)
	{
		h & hero;
		h & level;
		h & authorityRank;
	}
};

struct DLL_LINKAGE HeroCommandEnhancementDialog : public Query
{
	newHorizonsHeroes::CommandEnhancementOffer offer;
	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & offer;
	}
};

struct DLL_LINKAGE HeroCommandEnhancementChosen : public CPackForClient
{
	newHorizonsHeroes::CommandEnhancementOffer offer;
	int32_t choice = -1;
	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h)
	{
		h & offer;
		h & choice;
	}
};

/// The hero has reached the champion level. The two options follow from its rules.
struct DLL_LINKAGE HeroChampionClassDialog : public Query
{
	ObjectInstanceID hero;
	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & hero;
	}
};

struct DLL_LINKAGE HeroChampionClassChosen : public CPackForClient
{
	ObjectInstanceID hero;
	std::string championClass;
	void visitTyped(ICPackVisitor & visitor) override;
	template<typename Handler> void serialize(Handler & h)
	{
		h & hero;
		h & championClass;
	}
};

struct DLL_LINKAGE CommanderLevelUp : public Query
{
	PlayerColor player;
	ObjectInstanceID heroId;

	std::vector<ui32> skills; //0-5 - secondary skills, val-100 - special skill

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & player;
		h & heroId;
		h & skills;
	}
};

//A dialog that requires making decision by player - it may contain components to choose between or has yes/no options
//Client responds with QueryReply, where answer: 0 - cancel pressed, choice doesn't matter; 1/2/...  - first/second/... component selected and OK pressed
//Until sending reply player won't be allowed to take any actions
struct DLL_LINKAGE BlockingDialog : public Query
{
	enum { ALLOW_CANCEL = 1, SELECTION = 2, SAFE_TO_AUTOACCEPT = 4 };
	MetaString text;
	std::vector<Component> components;
	PlayerColor player;
	ui8 flags = 0;
	ui16 soundID = 0;

	bool cancel() const
	{
		return flags & ALLOW_CANCEL;
	}
	bool selection() const
	{
		return flags & SELECTION;
	}

	bool safeToAutoaccept() const
	{
		return flags & SAFE_TO_AUTOACCEPT;
	}

	BlockingDialog(bool yesno, bool Selection)
	{
		if(yesno) flags |= ALLOW_CANCEL;
		if(Selection) flags |= SELECTION;
	}
	BlockingDialog() = default;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & text;
		h & components;
		h & player;
		h & flags;
		h & soundID;
	}
};

struct DLL_LINKAGE GarrisonDialog : public Query
{
	ObjectInstanceID objid;
	ObjectInstanceID hid;
	bool removableUnits = false;
	MetaString customTitle;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & objid;
		h & hid;
		h & removableUnits;
		h & customTitle;
	}
};

struct DLL_LINKAGE ExchangeDialog : public Query
{
	PlayerColor player;

	ObjectInstanceID hero1;
	ObjectInstanceID hero2;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & player;
		h & hero1;
		h & hero2;
	}
};

struct DLL_LINKAGE TeleportDialog : public Query
{
	TeleportDialog() = default;

	TeleportDialog(const ObjectInstanceID & hero, const TeleportChannelID & Channel)
		: hero(hero)
		, channel(Channel)
	{
	}
	ObjectInstanceID hero;
	TeleportChannelID channel;
	TTeleportExitsList exits;
	bool impassable = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & hero;
		h & channel;
		h & exits;
		h & impassable;
	}
};

struct DLL_LINKAGE MapObjectSelectDialog : public Query
{
	PlayerColor player;
	Component icon;
	MetaString title;
	MetaString description;
	std::vector<ObjectInstanceID> objects;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & queryID;
		h & player;
		h & icon;
		h & title;
		h & description;
		h & objects;
	}
};

struct DLL_LINKAGE AdvmapSpellCast : public CPackForClient
{
	ObjectInstanceID casterID;
	SpellID spellID;
	template <typename Handler> void serialize(Handler & h)
	{
		h & casterID;
		h & spellID;
	}

protected:
	void visitTyped(ICPackVisitor & visitor) override;
};

/// Authoritative New Horizons state for the shared daily Adventure Spell
/// opportunity. The pack is emitted only after the adventure effect succeeds.
struct DLL_LINKAGE SetNewHorizonsAdventureSpellState : public CPackForClient
{
	ObjectInstanceID hid;
	bool castToday = false;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & hid;
		h & castToday;
	}
};

/// Authoritative New Horizons state for a hero's daily Inferno Castle Gate
/// opportunity.  The server emits this after a successful teleport so the
/// client mirror and save snapshots retain the same daily usage state.
struct DLL_LINKAGE SetNewHorizonsCastleGateState : public CPackForClient
{
	ObjectInstanceID hid;
	int32_t lastUseDay = -1;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & hid;
		h & lastUseDay;
	}
};

/// Authoritative daily use and pending first-combat penalty for Forced March.
struct DLL_LINKAGE SetNewHorizonsForcedMarchState : public CPackForClient
{
	ObjectInstanceID heroID = ObjectInstanceID::NONE;
	int32_t lastUseDay = -1;
	int32_t penaltyDay = -1;

	void visitTyped(ICPackVisitor & visitor) override;

	bool hasValidState() const
	{
		return heroID.hasValue()
			&& lastUseDay >= -1
			&& penaltyDay >= -1
			&& (penaltyDay == -1 || (lastUseDay >= 0 && penaltyDay == lastUseDay));
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Forced March state packet");

		h & heroID;
		h & lastUseDay;
		h & penaltyDay;

		if(!h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Forced March state packet");
	}
};

/// Authoritative weekly Recruitment Muster markers.  The stock mutation is
/// carried separately by SetAvailableCreatures; this packet mirrors the
/// server-authored hero and dwelling uses to every client so save/load and UI
/// availability agree with the simulation.
struct DLL_LINKAGE SetNewHorizonsMusterState : public CPackForClient
{
	ObjectInstanceID heroId;
	ObjectInstanceID targetId;
	int32_t lastUseWeek = -1;
	int32_t usesThisWeek = 0;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & heroId;
		h & targetId;
		h & lastUseWeek;
		h & usesThisWeek;
	}
};

/// Authoritative per-town Portal of Summoning source selection. The selected
/// dwelling keeps its own shared stock; this packet changes only the link.
struct DLL_LINKAGE SetPortalDwellingSource : public CPackForClient
{
	ObjectInstanceID townId = ObjectInstanceID::NONE;
	ObjectInstanceID sourceDwellingId = ObjectInstanceID::NONE;
	int32_t lastSelectionWeek = -1;
	int32_t selectionsThisWeek = 1;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && (townId == ObjectInstanceID::NONE || sourceDwellingId == ObjectInstanceID::NONE || lastSelectionWeek < 0
			|| selectionsThisWeek < 1 || selectionsThisWeek > 6))
			throw std::runtime_error("Invalid Portal source state packet");
		h & townId;
		h & sourceDwellingId;
		h & lastSelectionWeek;
		h & selectionsThisWeek;
		if(selectionsThisWeek < 1 || selectionsThisWeek > 6)
			throw std::runtime_error("Invalid Portal source selection count");
		if(!h.saving && (townId == ObjectInstanceID::NONE || sourceDwellingId == ObjectInstanceID::NONE || lastSelectionWeek < 0))
			throw std::runtime_error("Invalid Portal source state packet");
	}
};

/// Authoritative weekly Learning Mentor use for one hero.
struct DLL_LINKAGE SetNewHorizonsSageGuildVisit : public CPackForClient
{
	ObjectInstanceID hero = ObjectInstanceID::NONE;
	ObjectInstanceID town = ObjectInstanceID::NONE;
	SpellID revealedSpell = SpellID::NONE;
	void visitTyped(ICPackVisitor & visitor) override;
	bool hasValidState() const
	{
		return hero.hasValue() && town.hasValue() && hero != town
			&& (revealedSpell == SpellID::NONE || revealedSpell.hasValue());
	}
	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Sage visit packet");
		h & hero;
		h & town;
		h & revealedSpell;
		if(!h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Sage visit packet");
	}
};

struct DLL_LINKAGE SetNewHorizonsScholarMeeting : public CPackForClient
{
	ObjectInstanceID first = ObjectInstanceID::NONE;
	ObjectInstanceID second = ObjectInstanceID::NONE;
	int32_t week = -1;
	void visitTyped(ICPackVisitor & visitor) override;
	bool hasValidState() const { return first.hasValue() && second.hasValue() && first < second && week >= 0; }
	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Scholar meeting packet");
		h & first;
		h & second;
		h & week;
		if(!h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Scholar meeting packet");
	}
};

struct DLL_LINKAGE SetNewHorizonsLearningMentorState : public CPackForClient
{
	ObjectInstanceID heroId = ObjectInstanceID::NONE;
	int32_t lastUseWeek = -1;
	std::array<ObjectInstanceID, 2> recipientIds{ObjectInstanceID::NONE, ObjectInstanceID::NONE};

	void visitTyped(ICPackVisitor & visitor) override;

	bool hasValidState() const
	{
		if(!heroId.hasValue() || lastUseWeek < -1)
			return false;
		bool foundEmpty = false;
		for(const auto recipientId : recipientIds)
		{
			if(recipientId == ObjectInstanceID::NONE)
			{
				foundEmpty = true;
				continue;
			}
			if(lastUseWeek == -1 || !recipientId.hasValue() || recipientId == heroId || foundEmpty)
				return false;
		}
		return recipientIds[0] == ObjectInstanceID::NONE || recipientIds[0] != recipientIds[1];
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Learning Mentor state packet");

		h & heroId;
		h & lastUseWeek;
		h & recipientIds;
		if(!h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Learning Mentor state packet");
	}
};

/// Complete New Horizons Diplomacy usage and Recruitment Pact snapshot for one hero.
struct DLL_LINKAGE SetNewHorizonsDiplomacyState : public CPackForClient
{
	ObjectInstanceID heroId = ObjectInstanceID::NONE;
	int32_t peacemakerLastWeek = -1;
	ObjectInstanceID pacifiedCreatureId = ObjectInstanceID::NONE;
	int32_t tributeLastWeek = -1;
	int32_t pactExpiryDay = -1;

	void visitTyped(ICPackVisitor & visitor) override;

	bool hasValidState() const
	{
		return heroId.hasValue()
			&& peacemakerLastWeek >= -1
			&& tributeLastWeek >= -1
			&& pactExpiryDay >= -1
			&& (pacifiedCreatureId == ObjectInstanceID::NONE
				|| (pacifiedCreatureId.hasValue() && peacemakerLastWeek >= 0));
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Diplomacy state packet");

		h & heroId;
		h & peacemakerLastWeek;
		h & pacifiedCreatureId;
		h & tributeLastWeek;
		h & pactExpiryDay;
		if(!h.saving && !hasValidState())
			throw std::runtime_error("Invalid New Horizons Diplomacy state packet");
	}
};

/// March left carried onto a stack that absorbed other stacks outside an
/// exchange (the Skeleton Transformer output). March left only falls.
struct DLL_LINKAGE LowerStackMarchLeft : public CPackForClient
{
	ObjectInstanceID army;
	SlotID slot;
	int32_t day = -1;
	int32_t marchLeft = 10000;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & army;
		h & slot;
		h & day;
		h & marchLeft;
	}
};

/// Complete authoritative Demonic Reserve snapshot for one Inferno hero.
/// Active-army mutations use the ordinary stack packets; this packet keeps the
/// off-army owned troop pool identical on the server and every client.
struct DLL_LINKAGE SetNewHorizonsDemonicReserve : public CPackForClient
{
	ObjectInstanceID heroId;
	std::map<CreatureID, TQuantity> reserve;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & heroId;
		h & reserve;
	}
};

struct DLL_LINKAGE ShowWorldViewEx : public CPackForClient
{
	PlayerColor player;
	bool showTerrain; // TODO: send terrain state

	std::vector<ObjectPosInfo> objectPositions;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & showTerrain;
		h & objectPositions;
	}

protected:
	void visitTyped(ICPackVisitor & visitor) override;
};

struct DLL_LINKAGE PlayerMessageClient : public CPackForClient
{
	PlayerMessageClient() = default;
	PlayerMessageClient(const PlayerColor & Player, std::string Text)
		: player(Player)
		, text(std::move(Text))
	{
	}
	void visitTyped(ICPackVisitor & visitor) override;

	PlayerColor player;
	std::string text;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & text;
	}
};

struct DLL_LINKAGE CenterView : public CPackForClient
{
	PlayerColor player;
	int3 pos;
	ui32 focusTime = 0; //ms

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & pos;
		h & player;
		h & focusTime;
	}
};

struct DLL_LINKAGE ResponseStatistic : public CPackForClient
{
	PlayerColor player;
	StatisticDataSet statistic;

	void visitTyped(ICPackVisitor & visitor) override;

	template <typename Handler> void serialize(Handler & h)
	{
		h & player;
		h & statistic;
	}
};
