/*
 * BattleAction.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once
#include "Destination.h"
#include "HeroCommand.h"
#include "../GameConstants.h"

#include <utility>

class CBattleInfoCallback;

namespace battle
{
	class Unit;
}

/// A struct which handles battle actions like defending, walking,... - represents a creature stack in a battle
class DLL_LINKAGE BattleAction
{
public:
	BattleSide side; //who made this action
	ui32 stackNumber; //stack ID, -1 left hero, -2 right hero,
	EActionType actionType; //use ActionType enum for values

	SpellID spell;
	/// Selected Sorcery Magic Arrow charge level, not an additional Mana amount.
	/// Zero selects the ordinary cast; the saved rules determine each level's full price.
	si32 spellOvercharge = 0;
	/// Requests the target-aware Selective Dispel mode. The server validates
	/// the spell, hero and saved perk before accepting this optional mode.
	bool spellSelectiveDispel = false;
	/// Selects a saved New Horizons Cure affliction by its SPELL_EFFECT source
	/// identity. NONE means heal-only and is validated against current target state.
	SpellID spellCureAffliction = SpellID::NONE;
	/// Explicit physical status choice; no creature-source ID is reinterpreted as a spell.
	std::string spellCurePhysicalAffliction;
	/// Player-selected Purify effects. Each pair is (unit ID, source SpellID); SpellID::NONE
	/// is the named physical-Poison choice sentinel. Other IDs select complete SPELL_EFFECT groups.
	/// Repeated units are allowed up to the caster's per-stack Spell Power cap.
	std::vector<std::pair<int32_t, SpellID>> spellPurifyChoices;
	/// Requests the once-per-combat Sorcery Temporal Field variant of Slow.
	/// The server validates perk ownership, availability and cost.
	bool spellMassSlow = false;
	/// Request only: spent by the authority when the first declared strike occurs.
	bool perfectMoment = false;
	/// Canonical New Horizons Fire Wall placement direction.  The action's
	/// target contains the selected start hex; the server derives and validates
	/// the remaining two line hexes from this direction before casting.
	BattleHex::EDir spellFireWallDirection = BattleHex::NONE;
	/// Canonical New Horizons Shadow Gift sacrifice tier (10, 20 or 30 percent).
	/// Zero means no tier was selected and is invalid for an authoritative Gift cast.
	si32 spellShadowGiftSacrificePercent = 0;
	HeroCommand command = HeroCommand::NONE;
	/// Real Inferno reserve stack selected for Demonic Gating. The entire
	/// currently available stack is committed; no creatures are created.
	CreatureID gatingCreature;
	/// Marks a Skirmisher move-and-shoot command, distinct from ordinary melee
	/// WALK_AND_ATTACK so the server can validate the selected firing hex.
	bool archerySkirmisherAttack = false;
	/// Consecrated Arms 4: chosen prayer ordinals (one, or two with Antiphonal
	/// Prayer) and their single recipient among the Order's recipients.
	static constexpr uint32_t NO_PRAYER_RECIPIENT = std::numeric_limits<uint32_t>::max();
	std::vector<uint8_t> prayerChoices;
	uint32_t prayerRecipient = NO_PRAYER_RECIPIENT;

	BattleAction();
	bool operator==(const BattleAction &) const = default;
	/// Completes a native no-action activation without moving the stack.
	static BattleAction makeNoAction(const battle::Unit * stack);
	static BattleAction makeHeroCommand(BattleSide side, HeroCommand command);
	static BattleAction makeTargetedHeroCommand(BattleSide side, HeroCommand command, uint32_t targetUnitId);
	static BattleAction makePairedHeroCommand(BattleSide side, HeroCommand command, uint32_t firstUnitId, uint32_t secondUnitId);

	static BattleAction makeHeal(const battle::Unit * healer, const battle::Unit * healed);
	static BattleAction makeDefend(const battle::Unit * stack);
	static BattleAction makeWait(const battle::Unit * stack);
	static BattleAction makeMeleeAttack(const battle::Unit * stack, const BattleHex & destination, const BattleHex & attackFrom, bool returnAfterAttack = true);
	static BattleAction makeMeleeAttack(const battle::Unit* stack, const battle::Unit* target, const BattleHex& attackFrom, bool returnAfterAttack = true);
	static BattleAction makeShotAttack(const battle::Unit * shooter, const battle::Unit * target);
	static BattleAction makeWalkAndCast(const battle::Unit * stack, const BattleHex & castFrom, const battle::Unit * target, const SpellID & spellID);
	static BattleAction makeCreatureSpellcast(const battle::Unit * stack, const battle::Target & target, const SpellID & spellID);
	static BattleAction makeMove(const battle::Unit * stack, const BattleHex & dest);
	static BattleAction makeEndOFTacticPhase(BattleSide side);
	static BattleAction makeRetreat(BattleSide side);
	static BattleAction makeSurrender(BattleSide side);

	bool isTacticsAction() const;
	bool isUnitAction() const;
	bool isSpellAction() const;
	bool isBattleEndAction() const;
	std::string toString() const;

	void aimToHex(const BattleHex & destination);
	void aimToUnit(const battle::Unit * destination);

	battle::Target getTarget(const CBattleInfoCallback * cb) const;
	void setTarget(const battle::Target & target_);

	/// Non-writing closed-kind admission; requestEnvelope retains historical request diagnostics.
	void validatePhysicalCureSerialization(bool requestEnvelope = false) const;

	template <typename Handler> void validateWriteSerialization(Handler & h) const
	{
		if(!spellCurePhysicalAffliction.empty())
			validatePhysicalCureSerialization();
		if(h.saving && spellShadowGiftSacrificePercent != 0
			&& spellShadowGiftSacrificePercent != 10 && spellShadowGiftSacrificePercent != 20
			&& spellShadowGiftSacrificePercent != 30)
			throw std::runtime_error("Invalid Shadow Gift sacrifice choice");
	}

	template <typename Handler> void serializePrayerChoices(Handler & h)
	{
		h & prayerChoices;
		h & prayerRecipient;
		if(!h.saving && prayerChoices.size() > 2)
			throw std::runtime_error("Too many chosen prayers");
	}

	template <typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
			validateWriteSerialization(h);
		h & side;
		h & stackNumber;
		h & actionType;
		h & spell;
		h & target;
		h & perfectMoment;
		h & spellOvercharge;
		h & spellSelectiveDispel;
		h & spellCureAffliction;
		h & spellMassSlow;
		h & spellFireWallDirection;
		h & command;
		h & gatingCreature;
		h & archerySkirmisherAttack;
		h & spellShadowGiftSacrificePercent;
		h & spellPurifyChoices;
		h & spellCurePhysicalAffliction;
		serializePrayerChoices(h);
		if(!h.saving && !spellCurePhysicalAffliction.empty())
			validatePhysicalCureSerialization();
		if(!h.saving && spellShadowGiftSacrificePercent != 0
			&& spellShadowGiftSacrificePercent != 10 && spellShadowGiftSacrificePercent != 20
			&& spellShadowGiftSacrificePercent != 30)
			throw std::runtime_error("Invalid Shadow Gift sacrifice choice");
	}

	struct DestinationInfo
	{
		int32_t unitValue;
		BattleHex hexValue;
		bool operator==(const DestinationInfo &) const = default;

		template <typename Handler> void serialize(Handler & h)
		{
			h & unitValue;
			h & hexValue;
		}
	};

	std::vector<DestinationInfo> target;
};

DLL_EXPORT std::ostream & operator<<(std::ostream & os, const BattleAction & ba); //todo: remove
