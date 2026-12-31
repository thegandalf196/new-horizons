/*
 * Bonus.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "BonusSerializationContext.h"
#include "../battle/CreatureAbility.h"

#include "BonusEnum.h"
#include "BonusCustomTypes.h"
#include "Limiters.h"
#include "../serializer/Serializeable.h"
#include "../texts/MetaString.h"
#include "../filesystem/ResourcePath.h"
#include <vcmi/scripting/ApiTags.h>
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

class IBonusBearer;
class IPropagator;
class IUpdater;
class CSelector;
class IGameInfoCallback;
class BonusParameters;
struct Bonus;

namespace newHorizonsPlague
{
DLL_LINKAGE int32_t capturedPropagationLimit(const Bonus & marker);
}
namespace newHorizonsParalyzingGaze
{
DLL_LINKAGE bool validateMarker(const Bonus & bonus);
}
namespace newHorizonsSerpentsEmbrace
{
DLL_LINKAGE std::optional<uint32_t> sourceId(const Bonus & bonus);
}
namespace newHorizonsFrozen
{
DLL_LINKAGE std::optional<int32_t> markerApplicationRound(const Bonus & bonus);
}

namespace BonusMigration
{
DLL_LINKAGE bool migrateCombatAbility(Bonus & bonus);
}

namespace newHorizonsSwiftRebirth
{
DLL_LINKAGE bool isLifecycleMarker(const Bonus & bonus);
}

using TBonusListPtr = std::shared_ptr<BonusList>;
using TConstBonusListPtr = std::shared_ptr<const BonusList>;
using TPropagatorPtr = std::shared_ptr<const IPropagator>;
using TUpdaterPtr = std::shared_ptr<const IUpdater>;
using TBonusParametersPtr = std::shared_ptr<const BonusParameters>;

/// Struct for handling bonuses of several types. Can be transferred to any hero
struct DLL_LINKAGE Bonus : public std::enable_shared_from_this<Bonus>, public Serializeable, public scripting::ApiCopyable<Bonus>
{
	BonusDuration::Type duration = BonusDuration::PERMANENT; //uses BonusDuration values - 2 bytes
	si32 val = 0;
	si16 turnsRemain = 0; //used if duration is N_TURNS, N_DAYS or ONE_WEEK

	BonusValueType valType = BonusValueType::ADDITIVE_VALUE; // 1 byte
	BonusSource source = BonusSource::OTHER; //source type" uses BonusSource values - what gave that bonus - 1 byte
	BonusSource targetSourceType = BonusSource::OTHER;//Bonuses of what origin this amplifies, uses BonusSource values. Needed for PERCENT_TO_TARGET_TYPE. - 1 byte
	BonusLimitEffect effectRange = BonusLimitEffect::NO_LIMIT; // 1 byte
	BonusType type = BonusType::NONE; //uses BonusType values - says to what is this bonus - 2 bytes

	BonusSubtypeID subtype;
	BonusSourceID sid; //source id: id of object/artifact/spell
	std::string stacking; // bonuses with the same stacking value don't stack (e.g. Angel/Archangel morale bonus)

	TBonusParametersPtr parameters;
	TLimiterPtr limiter;
	TPropagatorPtr propagator;
	TUpdaterPtr updater;
	TUpdaterPtr propagationUpdater;

	ImagePath customIconPath;
	MetaString description;
	PlayerColor bonusOwner = PlayerColor::CANNOT_DETERMINE;
	// Target-relative provenance captured when an effect is applied. Unlike
	// bonusOwner (dynamic aura ownership), this survives control changes.
	bool appliedByEnemy = false;
	// Stable owner of the side that applied a spell effect. Unlike
	// appliedByEnemy, this can be compared with a new recipient after an effect
	// moves between units. Unknown legacy and non-spell bonuses use the sentinel.
	PlayerColor spellCasterOwner = PlayerColor::CANNOT_DETERMINE;
	// Continuous local spell-group age. Zero is historical/unknown; replacement
	// restarts age, whereas a duration-only refresh retains the original age.
	int64_t spellApplicationOrder = 0;
	// Optional status-level metadata. Several component bonuses may represent one
	// status; callers must use statusIdentity to group components when provided.
	std::vector<BonusStatusTag> statusTags;
	std::string statusIdentity;
	creatureAbility::Descriptor abilityDescriptor;
	static constexpr size_t MAX_STATUS_IDENTITY_LENGTH = 256;
	static bool isValidStatusTag(BonusStatusTag tag)
	{
		return tag == BonusStatusTag::DEBUFF || tag == BonusStatusTag::NON_TRANSFERABLE;
	}
	static bool isValidStatusIdentity(std::string_view identity)
	{
		if(identity.size() > MAX_STATUS_IDENTITY_LENGTH)
			return false;
		for(const unsigned char character : identity)
			if(character < 0x20 || character == 0x7f)
				return false;
		return true;
	}
	bool hasStatusMetadata() const
	{
		return !statusTags.empty() || !statusIdentity.empty();
	}
	bool hasValidStatusMetadata() const
	{
		if(!isValidStatusIdentity(statusIdentity) || (!statusIdentity.empty() && statusTags.empty()))
			return false;
		for(size_t index = 0; index < statusTags.size(); ++index)
		{
			if(!isValidStatusTag(statusTags[index]))
				return false;
			for(size_t previous = 0; previous < index; ++previous)
				if(statusTags[previous] == statusTags[index])
					return false;
		}
		return true;
	}
	static bool isValidSpellCasterOwner(PlayerColor owner)
	{
		return owner.isValidPlayer() || owner == PlayerColor::CANNOT_DETERMINE
			|| owner == PlayerColor::UNFLAGGABLE || owner == PlayerColor::NEUTRAL;
	}

	bool hidden = false;
	void validateConfusionPendingMarker() const;

	Bonus(BonusDuration::Type Duration, BonusType Type, BonusSource Src, si32 Val, BonusSourceID sourceID);
	Bonus(BonusDuration::Type Duration, BonusType Type, BonusSource Src, si32 Val, BonusSourceID sourceID, BonusSubtypeID subtype);
	Bonus(BonusDuration::Type Duration, BonusType Type, BonusSource Src, si32 Val, BonusSourceID sourceID, BonusSubtypeID subtype, BonusValueType ValType);
	Bonus(const Bonus & inst, const BonusSourceID & sourceId);
	Bonus() = default;

	// Each marker parser below refuses a malformed marker of its kind.
	template <typename Handler> void validateParalyzingGazeSerialization(Handler &) const
	{
		(void)newHorizonsParalyzingGaze::validateMarker(*this);
	}

	template <typename Handler> void validateSerpentsEmbraceSerialization(Handler &) const
	{
		(void)newHorizonsSerpentsEmbrace::sourceId(*this);
	}

	template <typename Handler> void validateFrozenSerialization(Handler &) const
	{
		(void)newHorizonsFrozen::markerApplicationRound(*this);
	}

	template <typename Handler> void validateTrainingSerialization(Handler &) const
	{
		if(stacking == "new-horizons:mercenaryCaptain")
		{
			if(source != BonusSource::SECONDARY_SKILL || sid.toString() != "new-horizons:diplomacy"
				|| type != BonusType::MORALE || val != 1 || valType != BonusValueType::ADDITIVE_VALUE
				|| duration != BonusDuration::ONE_BATTLE)
				throw std::runtime_error("Invalid typed Mercenary Captain bonus");
			return;
		}
		const bool field = stacking == "new-horizons:fieldInstructor";
		const bool drill = stacking == "new-horizons:drillSergeant";
		const bool reinforcement = stacking == "new-horizons:reinforcementDrill";
		if(!field && !drill && !reinforcement)
			return;
		if(source != BonusSource::SECONDARY_SKILL || sid.toString() != "new-horizons:recruitment"
			|| val != (reinforcement ? 2 : 1) || valType != BonusValueType::ADDITIVE_VALUE
			|| (field && (type != BonusType::PRIMARY_SKILL || subtype != BonusSubtypeID(PrimarySkill::ATTACK)
				|| duration != BonusDuration::PERMANENT))
			|| (drill && (type != BonusType::MORALE || duration != BonusDuration::ONE_BATTLE))
			|| (reinforcement && (type != BonusType::STACKS_INITIATIVE_FLAT
				|| duration != BonusDuration::N_TURNS || turnsRemain < 0 || turnsRemain > 1)))
			throw std::runtime_error("Invalid typed recruitment training bonus");
	}

	template <typename Handler> void validatePlagueSerialization(Handler &) const
	{
		(void)newHorizonsPlague::capturedPropagationLimit(*this);
	}

	template <typename Handler> void validateSwiftRebirthSerialization(Handler &) const
	{
		(void)newHorizonsSwiftRebirth::isLifecycleMarker(*this);
	}

	/// Non-writing admission for the two capabilities introduced in format1145.
	/// Canonical transient1152 marker classification shared by codec and owned snapshots.
	bool isExtendedOrdinarySpecialtyEffect() const;
	void validateAdjacencyCapabilitySerialization(BonusSerializationContext context) const;

	template <typename Handler> void validateStatusMetadataSerialization(Handler & h) const
	{
		if(h.saving && (spellApplicationOrder < 0
			|| (spellApplicationOrder != 0 && source != BonusSource::SPELL_EFFECT)))
			throw std::runtime_error("Cannot serialize spell-group application chronology");
		if(h.saving && !isValidSpellCasterOwner(spellCasterOwner))
			throw std::runtime_error("Invalid bonus spell caster owner provenance");
		if(h.saving && !hasValidStatusMetadata())
			throw std::runtime_error("Invalid bonus status metadata");
	}

	template <typename Handler> void validateWriteSerialization(Handler & h) const
	{
		if(h.saving) validateParalyzingGazeSerialization(h);
		if(h.saving) validateSerpentsEmbraceSerialization(h);
		if(h.saving)
		{
			validateTrainingSerialization(h);
			validatePlagueSerialization(h);
		}
		if(h.saving)
			validateSwiftRebirthSerialization(h);
		if(h.saving)
			validateFrozenSerialization(h);
		if(h.saving)
		{
			validateConfusionPendingMarker();
		}
		validateStatusMetadataSerialization(h);
		if((type == BonusType::RESERVED_TIME_STOP || type == BonusType::RESERVED_METAMAGIC_USES_PER_COMBAT))
			throw std::runtime_error("Retired bonus type is unsupported");
		if(h.saving)
			validateAdjacencyCapabilitySerialization(BonusSerializationContext::fromHandler(h));
	}

	template <typename Handler> void serialize(Handler &h)
	{
		// The Hazardous Beasts types came after the oldest supported format: a writer of an
		// older one refuses them rather than give its reader a number it takes for another type.
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_HAZARDOUS_BEASTS)
			&& (type == BonusType::BEAST_ABILITY || type == BonusType::IGNORES_OPPORTUNITY_ATTACKS))
			throw std::runtime_error("Cannot write this bonus type in an older format");
		if(h.saving && !h.hasFeature(Handler::Version::NEW_HORIZONS_ITEM_EFFECTS) && type >= BonusType::SCHOOL_SPELL_POWER)
			throw std::runtime_error("Cannot write this bonus type in an older format");
		validateWriteSerialization(h);
		h & duration;
		h & type;
		if((type == BonusType::RESERVED_TIME_STOP || type == BonusType::RESERVED_METAMAGIC_USES_PER_COMBAT))
			throw std::runtime_error("Retired bonus type is unsupported");
		h & subtype;
		h & source;
		h & val;
		h & sid;
		h & description;

		h & customIconPath;
		h & hidden;
		h & parameters;
		h & turnsRemain;
		h & valType;
		h & stacking;
		h & effectRange;
		h & limiter;
		h & propagator;
		h & updater;
		h & propagationUpdater;
		h & targetSourceType;
		h & appliedByEnemy;
		h & spellCasterOwner;
		if(!h.saving && !isValidSpellCasterOwner(spellCasterOwner))
			throw std::runtime_error("Invalid bonus spell caster owner provenance");
		h & statusTags;
		h & statusIdentity;
		if(!h.saving && !hasValidStatusMetadata())
			throw std::runtime_error("Invalid bonus status metadata");
		h & abilityDescriptor;
		if(!h.saving && abilityDescriptor) abilityDescriptor->validate();
		h & spellApplicationOrder;
		if(spellApplicationOrder < 0 || (spellApplicationOrder != 0 && source != BonusSource::SPELL_EFFECT))
			throw std::runtime_error("Invalid spell-group application chronology");
		if(!h.saving)
		{
			validateAdjacencyCapabilitySerialization(BonusSerializationContext::fromHandler(h));
			validateSerpentsEmbraceSerialization(h);
			validateParalyzingGazeSerialization(h);
			validateFrozenSerialization(h);
			validateSwiftRebirthSerialization(h);
			validateTrainingSerialization(h);
			validatePlagueSerialization(h);
			validateConfusionPendingMarker();
		}
	}


	static bool NDays(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::N_DAYS;
		return set != 0;
	}
	static bool NTurns(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::N_TURNS;
		return set != 0;
	}
	static bool OneDay(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::ONE_DAY;
		return set != 0;
	}
	static bool OneWeek(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::ONE_WEEK;
		return set != 0;
	}
	static bool OneBattle(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::ONE_BATTLE;
		return set != 0;
	}
	static bool Permanent(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::PERMANENT;
		return set != 0;
	}
	static bool UntilGetsTurn(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::STACK_GETS_TURN;
		return set != 0;
	}
	static bool UntilActivationEnds(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::STACK_ACTIVATION;
		return set != 0;
	}
	static bool UntilNextCreatureActivation(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION;
		return set != 0;
	}
	static bool UntilAttack(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::UNTIL_ATTACK;
		return set != 0;
	}
	static bool UntilTakingIndirectDamage(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::UNTIL_TAKING_INDIRECT_DAMAGE;
		return set != 0;
	}
	static bool untilAfterAttackSequence(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::UNTIL_AFTER_ATTACK_SEQUENCE;
		return set != 0;
	}
	static bool UntilBeingAttacked(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::UNTIL_BEING_ATTACKED;
		return set != 0;
	}
	static bool UntilCommanderKilled(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::COMMANDER_KILLED;
		return set != 0;
	}
	static bool UntilOwnAttack(const Bonus *hb)
	{
		auto set = hb->duration & BonusDuration::UNTIL_OWN_ATTACK;
		return set != 0;
	}
	inline bool operator == (const BonusType & cf) const
	{
		return type == cf;
	}
	inline void operator += (const ui32 Val) //no return
	{
		val += Val;
	}

	std::string Description(const IGameInfoCallback * cb, std::optional<si32> customValue = {}) const;
	JsonNode toJsonNode() const;

	std::shared_ptr<Bonus> addLimiter(const TLimiterPtr & Limiter); //returns this for convenient chain-calls
	std::shared_ptr<Bonus> addPropagator(const TPropagatorPtr & Propagator); //returns this for convenient chain-calls
	std::shared_ptr<Bonus> addUpdater(const TUpdaterPtr & Updater); //returns this for convenient chain-calls
	std::shared_ptr<Bonus> addPropagationUpdater(const TUpdaterPtr & Updater); //returns this for convenient chain-calls
};

DLL_LINKAGE std::ostream & operator<<(std::ostream &out, const Bonus &bonus);
