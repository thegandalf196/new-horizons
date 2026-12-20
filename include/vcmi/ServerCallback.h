/*
 * ServerCallback.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once

#include <cstdint>
#include <functional>
#include <set>
#include <stdexcept>

#include "scripting/ApiTags.h"

namespace vstd
{
	class RNG;
}

namespace newHorizonsCrossSchoolFormula { struct Receipt; }
namespace newHorizonsMetamagic { struct OverflowPrimaryDamage; }
namespace spells { struct AutomaticHeroCastReceipt; }
class SpellID;

namespace battle
{
	class Unit;
}

class IBattleInfoCallback;
class BattleID;
enum class BattleSide : int8_t;

struct CPackForClient;
struct BattleLogMessage;
struct BattleStackMoved;
struct BattleUnitsChanged;
struct SetStackEffect;
struct StacksInjured;
struct BattleObstaclesChanged;
struct CatapultAttack;

/// Read-only evaluation context only. Authoritative cast execution does not enter it.
enum class SpellEvaluationKind : uint8_t { OTHER, MANUAL_HERO, AUTOMATIC_HERO };

class DLL_LINKAGE ServerCallback : public scripting::ApiRawPointer<ServerCallback>
{
public:
	virtual ~ServerCallback() = default;
	/// Optional forecast resource scope; zero is the legacy no-op token.
	virtual uint64_t beginSpellEvaluation(SpellEvaluationKind, BattleSide, const SpellID &) { return 0; }
	virtual void admitSpellEvaluation(uint64_t, int32_t, bool) {}
	/// Exact native concentration delegation only, never an additional cast.
	virtual void allowSpellEvaluationDelegation(uint64_t) {}
	virtual void endSpellEvaluation(uint64_t, bool) noexcept {}

	virtual void complain(const std::string & problem) = 0;
	virtual bool describeChanges() const = 0;

	virtual vstd::RNG * getRNG() = 0;

	/// Rolls a chance-based combat ability of the given unit
	virtual bool rollCombatAbility(const IBattleInfoCallback & battle, const battle::Unit & actor, int percentageChance) = 0;
	/// Rolls a chance-based combat ability against a hostile recipient. Older callbacks
	/// preserve the original single-draw behavior unless they support adverse-result rerolls.
	virtual bool rollHostileCombatAbility(const IBattleInfoCallback & battle, const battle::Unit & actor,
		const battle::Unit & recipient, int percentageChance)
	{
		(void)recipient;
		return rollCombatAbility(battle, actor, percentageChance);
	}
	/// Resolve a classified adverse result for its affected army. Older callbacks
	/// keep a single draw; authoritative battle callbacks may spend a reroll.
	virtual bool resolveAdverseCombatRoll(const BattleID &, BattleSide, bool, bool,
		const std::function<bool()> & draw)
	{
		return draw();
	}
	/// Resolve Attacks of Opportunity when a unit leaves `fromHex` toward `toHex` during forced displacement.
	/// Returns false if the mover was killed or stopped (e.g. rooted) before leaving `fromHex`.
	virtual bool resolveOpportunityAttacksOnLeave(const BattleID &, uint32_t, int16_t, int16_t,
		std::set<uint32_t> &)
	{
		return true;
	}

	virtual void apply(CPackForClient & pack) = 0;

	virtual void apply(BattleLogMessage & pack) = 0;
	virtual void apply(BattleStackMoved & pack) = 0;
	virtual void apply(BattleUnitsChanged & pack) = 0;
	virtual void apply(SetStackEffect & pack) = 0;
	virtual void apply(StacksInjured & pack) = 0;
	virtual void apply(BattleObstaclesChanged & pack) = 0;
	virtual void apply(CatapultAttack & pack) = 0;

	/// Records a completed hero spell in a detached projection; live callbacks do not mutate battle state.
	virtual void recordCrossSchoolFormulaCast(BattleSide, const newHorizonsCrossSchoolFormula::Receipt &) {}
	/// Observe only successfully applied canonical Inspiration/Spellshock packets, in
	/// application order. Detached valuation may retain them; live/default is inert.
	virtual void recordArcaneInspirationEffects(const SetStackEffect &) {}
	/// Trusted effect acceptance receipt. Live/default callbacks retain no observer state.
	virtual void recordResolvedSpellRecipient(uint32_t) {}
	/// Original native pre-casualty witness; only a cast-local recorder retains it.
	virtual void recordMetamagicOverflowPrimary(const newHorizonsMetamagic::OverflowPrimaryDamage &) {}
	virtual void recordCompletedHeroSpellCast(BattleSide side) { (void)side; }
	/// Detached accepted-cast receipt; live state is changed only by BattleSpellCast.
	/// Detached branches override this; live state uses its validated BattleSpellCast receipt.
	virtual void recordCompletedWisdomSpellCast(BattleSide, const SpellID &, int32_t, bool) {}
	virtual void recordExtendSpellCast(BattleSide) {}
	/// Records the saved level of a completed hero spell in a detached projection.
	/// The default preserves older callbacks while remaining a no-op for live state.
	/// Automatic HERO casts preserve real spell-completion hooks but cannot
	/// consume/grant Hero Action allowances. Unsupported projections fail
	/// explicitly instead of silently forgetting a combat-use/readiness change.
	virtual void recordCompletedAutomaticHeroSpellCast(BattleSide, const SpellID &,
		const spells::AutomaticHeroCastReceipt &)
	{
		throw std::logic_error("Projection does not support automatic hero spell completion");
	}
	virtual void recordCompletedHeroSpellCast(BattleSide side, int32_t spellLevel)
	{
		(void)spellLevel;
		recordCompletedHeroSpellCast(side);
	}
};
