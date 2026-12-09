/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <set>
#include "HypotheticTentRiders.h"
#include "SylvanTacticsProjection.h"
#include "../../lib/battle/StrongholdArmyCasualties.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "ArcaneInspirationProjection.h"
#include "ConsecratedStrikeProjection.h"
#include "../../lib/battle/NewHorizonsFactionSpellDamage.h"
#include "../../lib/battle/NewHorizonsReactiveDefense.h"

struct BattleStackAttacked;
class UnitChanges;

/// One already accepted projected damage packet. The existing caller owns its
/// target order and completion boundary; this object neither selects actions
/// nor classifies generic removal as combat destruction.
class PhysicalStrikeProjection
{
public:
	struct Destruction
	{
		uint32_t unit;
		std::optional<newHorizonsReactiveDefense::Destruction> solidarity;
		/// Creatures before the hit while an opposing Reliquary harvests souls; -1 otherwise.
		int32_t countBefore = -1;
	};
private:
	HypotheticBattle * branch;
	sylvanTacticsAI::StrikeProjection sylvan;
	arcaneInspirationAI::StrikeProjection inspiration;
	consecratedArmsAI::StrikeProjection consecrated;
	struct Death
	{
		uint32_t actor;
		Destruction victim;
	};
	std::vector<Death> deaths;
	std::vector<newHorizonsStrongholdCombat::ArmyCasualtyReceipt> vendettaCasualties;
	std::vector<newHorizonsCartEffects::PrimaryHit> cartHits;
	std::set<uint32_t> poisonSpent;
	/// Yurt tonic strikes: attacker and HP removed, resolved after the strike's aftermath.
	std::vector<std::pair<uint32_t, int64_t>> tonicStrikes;
	std::vector<std::pair<uint32_t, newHorizonsOrdinaryStrike::EffectPlan>> exposures;
	std::vector<std::pair<uint32_t, newHorizonsOrdinaryStrike::EffectPlan>> specialtyEvents;
public:
	explicit PhysicalStrikeProjection(HypotheticBattle * value) : branch(value), sylvan(value), inspiration(value), consecrated(value) {}
	/// Probe consumers which read the actor after committing its strike resources.
	static bool needsPostAttackState(const CBattleInfoCallback &, const battle::Unit &, bool shooting);
	static bool needsExposureProjection(const CBattleInfoCallback &);
	static bool needsProjection(const CBattleInfoCallback &, const battle::Unit *, const battle::Unit *);
	/// Explicit damage only. Generic removal, value restoration and spawn wounds are not events.
	static std::optional<Destruction> captureForecastDamage(
		const HypotheticBattle &, const battle::Unit &);
	static std::vector<Destruction> captureDamagePacket(
		const HypotheticBattle &, std::span<const BattleStackAttacked>);
	static std::vector<Destruction> captureDamagePacket(
		const HypotheticBattle &, std::span<const UnitChanges>);
	static void completeDamagePacket(HypotheticBattle &,
		std::span<const Destruction>);
	static int64_t applyExpectedReactionDamage(HypotheticBattle &, const BattleAttackInfo &, battle::CUnitState &);
	DLL_LINKAGE void damage(const CBattleInfoCallback &, const BattleAttackInfo &, battle::CUnitState &,
		int64_t &, battle::DamageProvenance);
	DLL_LINKAGE void finish(uint32_t attackerId);
	bool uncertainAfflictions() const { return consecrated.uncertainAfflictions(); }
	std::pair<float, float> reprisalValue(DamageCache & cache, const std::shared_ptr<CBattleInfoCallback> & source, PlayerColor reference) const;
	/// Final-snapshot replay includes unharmed Demon recipients outside the
	/// selected attack's affectedUnits. Only explicitly admitted effect overlays transfer.
	static void restoreEffects(HypotheticBattle & destination, const HypotheticBattle & captured);
};
