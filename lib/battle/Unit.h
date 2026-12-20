/*
 * Unit.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include <vcmi/Creature.h>
#include <vcmi/scripting/ApiTags.h>
#include <vcmi/spells/Caster.h>

#include <algorithm>

#include "../bonuses/Bonus.h"
#include "../bonuses/IBonusBearer.h"

#include "IUnitInfo.h"
#include "BattleHexArray.h"
#include "UnitHotStats.h"

enum class EMetaText : uint8_t;
class MetaString;
class JsonNode;
class JsonSerializeFormat;

class ITranslator;

namespace battle
{

namespace BattlePhases
{
	enum Type
	{
		SIEGE, // turrets/catapult,
		NORMAL, // normal (unmoved) creatures, other war machines,
		WAIT_MORALE, // waited creatures that had morale,
		WAIT, // rest of waited creatures
		NUMBER_OF_PHASES // number of phases.
	};
}

/// Damage origin is explicit because some defensive effects apply only to
/// physical creature damage, not every hit that eventually reduces Health.
enum class DamageProvenance : uint8_t
{
	OTHER,
	PHYSICAL_CREATURE,
	SPELL,
	MAGICAL_CREATURE,
};

// Healed HP (also drained life) and resurrected units info
struct HealInfo
{
	HealInfo() = default;
	HealInfo(int64_t healedHP, int32_t resurrected)
		: healedHealthPoints(healedHP), resurrectedCount(resurrected)
	{ }

	int64_t healedHealthPoints = 0;
	int32_t resurrectedCount = 0;

	HealInfo & operator+=(const HealInfo & other)
	{
		healedHealthPoints += other.healedHealthPoints;
		resurrectedCount += other.resurrectedCount;
		return *this;
	}
};

class CUnitState;

class DLL_LINKAGE Unit : public IUnitInfo, public spells::Caster, public virtual IBonusBearer, public ACreature, public	scripting::ApiRawPointer<Unit>
{
	static BattleHexArray::ArrayOfBattleHexArrays precomputeUnitHexes(BattleSide side, bool twoHex);

public:
	virtual ~Unit();

	virtual bool doubleWide() const = 0;

	virtual int32_t creatureIndex() const = 0;
	virtual CreatureID creatureId() const = 0;
	virtual int32_t creatureLevel() const = 0;
	/// Level of this unit rather than the tier of its creature - the two differ for a commander,
	/// which levels up on its own. Same as creatureLevel unless overridden.
	virtual int32_t unitLevel() const;
	virtual int32_t creatureCost() const = 0;
	virtual int32_t creatureIconIndex() const = 0;

	virtual bool ableToRetaliate() const = 0;
	virtual bool alive() const = 0;
	virtual bool isGhost() const = 0;
	virtual bool isFrozen() const = 0;
	/// Original hero-side marks and original-stack Gate use survive control changes.
	virtual bool hasOpenedDemonicGate() const { return false; }
	/// Stable hero side only for natively applied spell Poison; legacy/creature Poison is NONE.
	virtual BattleSide physicalPoisonSpellOrigin() const { return BattleSide::NONE; }

	bool isDead() const;
	bool isTurret() const;
	bool isCatapult() const;
	bool isBallista() const;
	bool isFirstAidTent() const;
	bool isAmmoCart() const;
	virtual bool isValidTarget(bool allowDead = false) const = 0; //non-turret non-ghost stacks (can be attacked or be object of magic effect)

	virtual bool isHypnotized() const = 0;
	virtual bool isInvincible() const = 0;
	/// Slots and current validity key for answers memoised by battle::hotStat.
	/// Unit kinds without a complete validity key memoise nothing.
	virtual UnitHotStatsAccess hotStatsAccess() const { return {}; }

	virtual bool isClone() const = 0;
	virtual bool hasClone() const = 0;

	virtual bool canCast() const = 0;
	virtual bool isCaster() const = 0;
	virtual bool canShootBlocked() const = 0;
	virtual bool canShoot() const = 0;
	virtual bool isShooter() const = 0;
	/// Returns the ordinary, limiter-correct bonus view before New Horizons
	/// creature-ability suppression. Views that layer suppression over another
	/// unit must override this to avoid making a temporary filter irreversible.
	virtual TConstBonusListPtr getBonusesBeforeCreatureAbilitySuppression(
		const CSelector & selector, const std::string & cachingStr = {}, bool unstacked = false) const
	{
		return unstacked ? getUnstackedBonuses(selector) : getAllBonuses(selector, cachingStr);
	}
	int32_t getElementalSpellDamageBonus(SpellDamageElement element) const override;
	bool isMeleeAttacker() const;
	bool isSummoned() const;
	bool hasImmunity(SpellID spell) const;
	bool hasAbsoluteImmunity(SpellID spell) const;

	/// returns initial size of this unit
	virtual int32_t getCount() const = 0;
	/// Surviving creatures in the combat-entry species, including currently
	/// restored creatures. A battle-form view must override this count.
	virtual int32_t getCurrentOriginalCreatureCount() const { return getCount(); }

	/// returns remaining health of first unit
	virtual int32_t getFirstHPleft() const = 0;
	/// Quartermaster Spare Parts: the next hit on this Cart or Tent removes no hit marker.
	virtual bool hasSparePart() const { return false; }
	/// Arcane Capacitor: Magical Damage Reduction removed from this unit, in basis points (0-10000).
	virtual int32_t magicalProtectionShredBasisPoints() const { return 0; }
	/// Hellforge: burning hex awaiting this stack's next activation end, or BattleHex::INVALID.
	virtual BattleHex burningIgnitionHex() const { return BattleHex::INVALID; }
	virtual std::optional<int64_t> maximumBodyDamageForCasualties(int32_t) const { return std::nullopt; }

	/// returns total amount of killed in this unit
	virtual int32_t getKilled() const = 0;

	/// returns casualties whose remains cannot be restored or harvested
	virtual int32_t getUnusableRemains() const { return 0; }
	/// Independent, non-resistance magical mitigation supplied by the captured unit environment.
	virtual newHorizonsCartEffects::UnitPassives cartPassives() const { return {}; }
	virtual int32_t intrinsicMagicalDamageReductionPercent() const { return 0; }
	virtual int32_t intrinsicPhysicalDamageReductionPercent() const { return 0; }
	virtual newHorizonsNecromancy::CombatPassives necromancyCombatPassives() const { return {}; }
	virtual newHorizonsElementalAttunement::UnitPassives elementalAttunementPassives() const { return {}; }

	/// returns total health that unit still has
	virtual int64_t getAvailableHealth() const = 0;
	/// Total missing HP across living creatures, excluding temporary battle hit points.
	virtual int64_t getSurvivingMissingHealth() const
	{
		return std::max<int64_t>(0, static_cast<int64_t>(getCount()) * getMaxHealth() - getAvailableHealth());
	}

	/// returns total health that unit had initially
	virtual int64_t getTotalHealth() const = 0;
	/// Shadow Gift's creature HP resource excludes temporary hit points. Phantom
	/// Army units expose their current integrity pool instead.
	virtual int64_t getShadowGiftCurrentHealth() const { return getAvailableHealth(); }
	/// Effective Shadow Gift maximum for this battle, separate from per-creature
	/// STACK_HEALTH. Phantom Army units expose their integrity cap instead.
	virtual int64_t getShadowGiftMaximumHealth() const { return getTotalHealth(); }
	/// Cumulative absolute maximum-HP cap removed by Shadow Gift this battle.
	virtual int64_t getShadowGiftMaximumHealthLost() const { return 0; }
	/// Current separate durability pool for a Phantom Army stack, or zero for ordinary units.
	virtual int64_t getPhantomIntegrity() const { return 0; }
	/// Initial separate durability pool for a Phantom Army stack, or zero for ordinary units.
	virtual int64_t getPhantomInitialIntegrity() const { return 0; }
	/// Remaining separate Guardian Spirit pool for a protected stack.
	virtual int64_t getGuardianSpiritHitPoints() const { return 0; }
	virtual int64_t getRedemptionShieldHitPoints() const { return 0; }
	virtual int64_t getRedemptionShieldCapacity() const { return 0; }
	/// Metamagic 6 Arcane Ward pool; it expires at the start of the next round.
	virtual int64_t getArcaneWardHitPoints() const { return 0; }
	virtual int64_t getArcaneWardCapacity() const { return 0; }
	virtual bool hasCompletedActionThisRound() const { return false; }
	/// Remaining rounds on the active Guardian Spirit marker, or zero when inactive.
	virtual int32_t getGuardianSpiritRoundsRemaining() const { return 0; }
	/// Frozen battle-start maximum aggregate HP used by Elemental Rebirth; zero when not captured.
	virtual int64_t getBattleStartMaximumAggregateHP() const { return 0; }
	/// Immutable aggregate HP assigned to a first-generation Rebirth output; zero for other units.
	virtual int64_t getRebirthOriginalAggregateHP() const { return 0; }
	/// Bloodrage earned personally by this stack, in percentage points.
	virtual int32_t getPersonalBloodrageIncrement() const { return 0; }

	virtual int getTotalAttacks(bool ranged) const = 0;
	/// Creature Defense with the temporary bonus granted by the Defend action removed.
	/// Damage rules that pierce mundane defensive stances use this so they do not
	/// accidentally bypass the stack's ordinary Creature Defense as well.
	virtual int getDefenseIgnoringDefensiveStance(bool ranged) const { return getDefense(ranged); }

	virtual BattleHex getPosition() const = 0;
	virtual void setPosition(const BattleHex & hex) = 0;

	virtual bool canMove(int turn = 0) const = 0; //if stack can move
	virtual bool defended(int turn = 0) const = 0;
	/// True while this unit is Holding (Defended without moving in that activation, or Last Stand).
	virtual bool holding(int turn = 0) const { return defended(turn); }
	/// True during a two-step activation after moving when a closing action is still pending.
	virtual bool hasMovedThisActivation() const { return false; }
	virtual bool moved(int turn = 0) const = 0; //if stack was already moved this turn
	/// True after the synthetic queue activation used to advance a stopped unit.
	/// This is scheduling state, not permission to move or act.
	virtual bool willMove(int turn = 0) const = 0; //if stack has remaining move this turn
	virtual bool waited(int turn = 0) const = 0;
	/// True while a stack's one-shot Battlecraft bonus from Waiting is armed.
	virtual bool battlecraftWaitBonusAvailable() const { return false; }

	virtual std::shared_ptr<Unit> acquire() const = 0;
	virtual std::shared_ptr<CUnitState> acquireState() const = 0;
	/// Internal complete-form source hook. Ordinary/native providers keep legacy fallback.
	virtual TConstBonusListPtr ownedNativeFormBonuses(const CUnitState &, const CSelector &, bool) const { return {}; }

	virtual BattlePhases::Type battleQueuePhase(int turn) const = 0;

	virtual std::string getDescription() const;

	const BattleHexArray & getSurroundingHexes(const BattleHex & assumedPosition = BattleHex::INVALID) const; // get six or 8 surrounding hexes depending on creature size

	/// Returns list of hexes (head positions for double-wide units) from which attacker can attack this unit
	BattleHexArray getAttackableHexes(const Unit * attacker) const;
	static const BattleHexArray & getSurroundingHexes(const BattleHex & position, bool twoHex, BattleSide side);

	bool coversPos(const BattleHex & position) const; //checks also if unit is double-wide

	/// Returns the direction the double-wide unit is facing; returns NONE for single-hex units
	BattleHex::EDir headDirection() const;

	const BattleHexArray & getHexes() const; //up to two occupied hexes, starting from front
	const BattleHexArray & getHexes(const BattleHex & assumedPos) const; //up to two occupied hexes, starting from front
	static const BattleHexArray & getHexes(const BattleHex & assumedPos, bool twoHex, BattleSide side);

	BattleHex occupiedHex() const; //returns number of occupied hex (not the position) if stack is double wide; otherwise -1
	BattleHex occupiedHex(const BattleHex & assumedPos) const; //returns number of occupied hex (not the position) if stack is double wide and would stand on assumedPos; otherwise -1
	static BattleHex occupiedHex(const BattleHex & assumedPos, bool twoHex, BattleSide side);

	///MetaStrings
	void addText(MetaString & text, EMetaText type, int32_t serial) const;
	void addNameReplacement(MetaString & text) const;
	void addNameReplacement(MetaString & text, TQuantity count) const;
	std::string formatGeneralMessage(const int32_t baseTextId, const ITranslator * translator) const;

	int getRawSurrenderCost() const;

	//IConstBonusProvider
	const IBonusBearer* getBonusBearer() const override;

	//NOTE: save could possibly be const, but this requires heavy changes to Json serialization,
	//also this method should be called only after modifying object
	virtual JsonNode save() = 0;
	virtual void load(const JsonNode & data) = 0;

	virtual void damage(int64_t & amount) = 0;
	virtual HealInfo heal(int64_t & amount, EHealLevel level, EHealPower power) = 0;
	/// Eligible raw HP before incoming reductions; read-only and creates no health.
	virtual int64_t healingCapacity(int64_t requested, EHealLevel level, EHealPower power) const;
};

/// Maximum health for a battle unit, using Phantom Army's initial integrity
/// pool while that profile is present instead of the creature stack's nominal
/// health total.
inline int64_t getMaximumHealth(const Unit & unit)
{
	const int64_t phantomIntegrity = unit.getPhantomInitialIntegrity();
	return phantomIntegrity > 0 ? phantomIntegrity : unit.getTotalHealth();
}

class DLL_LINKAGE UnitInfo final : public scripting::ApiSerializable<UnitInfo>
{
public:
	uint32_t id = 0;
	TQuantity count = 0;
	CreatureID type;
	BattleSide side = BattleSide::NONE;
	BattleHex position;
	bool summoned = false;
	/// True only for a temporary stack created by a Nature spell.
	bool natureSummoned = false;
	/// Zero means combat-long; otherwise counts remaining round boundaries.
	int32_t summonRoundsRemaining = 0;
	/// Initial Phantom Army durability pool. Zero means this is an ordinary unit.
	int64_t phantomIntegrity = 0;
	/// Number of battle rounds the Phantom Army profile lasts.
	int32_t phantomDuration = 0;
	/// Exact initial aggregate HP for a first-generation Elemental Rebirth output; zero otherwise.
	int64_t rebirthOriginalAggregateHP = 0;

	void serializeJson(JsonSerializeFormat & handler);

	void save(JsonNode & data);
	void load(uint32_t id_, const JsonNode & data);
	/// Owned metadata only; no native identifier fallback when the domain is absent.
	void save(JsonNode & data, const UnitCreatureResolver & resolver);
	void load(uint32_t id_, const JsonNode & data, const UnitCreatureResolver & resolver);

	template<typename Serializer>
	void serializeScript(Serializer & s)
	{
		s("count",    count,    "Number of creatures in the stack.");
		s("type",     type,     "Creature type of this stack.");
		s("side",     side,     "Battle side the stack belongs to (attacker or defender).");
		s("position", position, "Position of the stack on the battlefield. For double-wide units this is their front hex");
		s("summoned", summoned, "True if the stack was summoned mid-battle and was not part of the initial army.");
		s("natureSummoned", natureSummoned, "True if this temporary stack was created by a Nature spell.");
		s("summonRoundsRemaining", summonRoundsRemaining, "Temporary summon lifetime in rounds; zero means combat-long.");
		s("phantomIntegrity", phantomIntegrity, "Initial separate durability pool for a Phantom Army stack; zero for other stacks.");
		s("phantomDuration", phantomDuration, "Number of battle rounds the Phantom Army profile lasts.");
	}
private:
	void serializeFields(JsonSerializeFormat & handler, const UnitCreatureResolver * resolver);
};

}
