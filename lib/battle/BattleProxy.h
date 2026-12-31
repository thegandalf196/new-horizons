/*
 * BattleProxy.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#pragma once
#include "CBattleInfoCallback.h"
#include "IBattleState.h"

class DLL_LINKAGE BattleProxy : public CBattleInfoCallback, public IBattleState
{
public:
	using Subject = std::shared_ptr<CBattleInfoCallback>;

	BattleProxy(Subject subject_);
	~BattleProxy();

	//////////////////////////////////////////////////////////////////////////
	// IBattleInfo
	const IBattleInfo * getBattle() const override;
	std::optional<PlayerColor> getPlayerID() const override;
	VisibleHeroPolicy battleGetVisibleHeroPolicy(BattleSide side) const override;

	int32_t getActiveStackID() const override;
	int32_t getActivationSerial() const override { return subject->getBattle()->getActivationSerial(); }
	int32_t getMoraleExtraDamagePercent() const override { return subject->getBattle()->getMoraleExtraDamagePercent(); }

	TStacks getStacksIf(const TStackFilter & predicate) const override;

	battle::Units getUnitsIf(const battle::UnitFilter & predicate) const override;

	BattleField getBattlefieldType() const override;
	TerrainId getTerrainType() const override;

	ObstacleCList getAllObstacles() const override;

	PlayerColor getSidePlayer(BattleSide side) const override;
	const CArmedInstance * getSideArmy(BattleSide side) const override;
	const CGHeroInstance * getSideHero(BattleSide side) const override;
	/// A hidden side's stack is read through the subject, which this view's hero access would not allow.
	newHorizonsHeroes::LeadershipStackReadout battleLeadershipReadout(const battle::Unit * unit) const override;
	int64_t getResidualLifeDamage(BattleSide side) const override { return subject->getBattle()->getResidualLifeDamage(side); }
	int32_t getTemporaryBufferRemaining(BattleSide side) const override
	{
		return subject->getBattle()->getTemporaryBufferRemaining(side);
	}
	int32_t getFirstRoundMoraleModifier(BattleSide side) const override
	{
		return subject->getBattle()->getFirstRoundMoraleModifier(side);
	}
	int battleGetPerkMagicalReductionBasisPoints(const battle::Unit * unit) const override;

	ui8 getTacticDist() const override;
	BattleSide getTacticsSide() const override;
	int32_t getRound() const override;

	const CGTownInstance * getDefendedTown() const override;
	EWallState getWallState(EWallPart partOfWall) const override;
	int32_t getWallStructuralHP(EWallPart partOfWall) const override;
	int32_t getWallStructuralMaximumHP(EWallPart partOfWall) const override;
	EGateState getGateState() const override;

	const JsonNode & getHeroCommandRules() const override { return subject->getBattle()->getHeroCommandRules(); }
	const JsonNode & getMagicRules() const override { return subject->getBattle()->getMagicRules(); }
	std::shared_ptr<const nativeRules::CapturedRuleDocument> getCapturedMagicRules() const override { return subject->getBattle()->getCapturedMagicRules(); }
	const SeizeInitiativeState & getSeizeInitiativeState() const override { return subject->getBattle()->getSeizeInitiativeState(); }
	bool isTournamentFight() const override { return subject->getBattle()->isTournamentFight(); }
	const battleStalemate::State & getStalemateState() const override { return subject->getBattle()->getStalemateState(); }
	const newHorizonsCrisisCommand::State & getCrisisCommandState() const override
	{
		return subject->getBattle()->getCrisisCommandState();
	}
	const WisdomCombatState & getWisdomCombatState(BattleSide side) const override
	{
		return subject->getBattle()->getWisdomCombatState(side);
	}
	bool hasCompletedHeroSpellCast(BattleSide side) const override
	{
		return subject->getBattle()->hasCompletedHeroSpellCast(side);
	}
	bool hasCompletedHeroSpellLevel(BattleSide side, int32_t level) const override
	{
		return subject->getBattle()->hasCompletedHeroSpellLevel(side, level);
	}
	uint8_t getStaffbreakerStacks(BattleSide side) const override
	{
		return subject->getBattle()->getStaffbreakerStacks(side);
	}
	const newHorizonsCrossSchoolFormula::State & getCrossSchoolFormulaState(BattleSide side) const override
	{
		return subject->getBattle()->getCrossSchoolFormulaState(side);
	}
	const HeroActionAllowanceState & getHeroActionAllowances(BattleSide side) const override
	{
		return subject->getBattle()->getHeroActionAllowances(side);
	}
	const MetamagicDoubleCastState & getMetamagicDoubleCastState(BattleSide side) const override
	{
		return subject->getBattle()->getMetamagicDoubleCastState(side);
	}
	const DoubleCommandState & getDoubleCommandState(BattleSide side) const override
	{
		return subject->getBattle()->getDoubleCommandState(side);
	}
	const PreCombatOrderState & getPreCombatOrderState(BattleSide side) const override
	{
		return subject->getBattle()->getPreCombatOrderState(side);
	}
	const BattleDeploymentState & getDeploymentState() const override;
	const newHorizonsCreatures::CreatureCategoryRules & getCreatureCategoryRules() const override { return subject->getBattle()->getCreatureCategoryRules(); }
	bool getHeroCommandUsed(BattleSide side) const override { return subject->getBattle()->getHeroCommandUsed(side); }
	HeroCommand getActiveDoctrine(BattleSide side) const override { return subject->getBattle()->getActiveDoctrine(side); }
	HeroCommand getActiveOrder(BattleSide side) const override { return subject->getBattle()->getActiveOrder(side); }
	HeroCommand getStance(BattleSide side) const override { return subject->getBattle()->getStance(side); }
	bool changedPlaceThisRound(uint32_t unitId) const override { return subject->getBattle()->changedPlaceThisRound(unitId); }
	std::vector<HeroOrderState> getHeroOrderStates(BattleSide side) const override
	{
		return subject->getBattle()->getHeroOrderStates(side);
	}
	std::optional<FocusFireState> getFocusFireState(BattleSide side) const override
	{
		return subject->getBattle()->getFocusFireState(side);
	}
	int32_t getCastSpells(BattleSide side) const override;
	int32_t getEnchanterCounter(BattleSide side) const override;
	bool getTemporalFieldUsed(BattleSide side) const override;
	const newHorizonsCommand::ResourceState & getCommandResources(BattleSide side) const override;
	uint8_t getElementalAttunementMask(BattleSide side) const override;
	const newHorizonsHeroes::LeadershipComposition & getLeadershipComposition(BattleSide side) const override;
	const newHorizonsElementalAttunement::Profile & getElementalAttunementProfile(BattleSide side) const override;
	int32_t getBloodrageDamagePercent(BattleSide side) const override
	{
		return subject->getBattle()->getBloodrageDamagePercent(side);
	}
	int32_t getBloodrageRank(BattleSide side) const override
	{
		return subject->getBattle()->getBloodrageRank(side);
	}
	int32_t getBloodrageCapPercent(BattleSide side) const override
	{
		return subject->getBattle()->getBloodrageCapPercent(side);
	}
	int32_t getBloodrageSpeedBonus(BattleSide side) const override
	{
		return subject->getBattle()->getBloodrageSpeedBonus(side);
	}
	int32_t getBloodrageAdditionalRetaliations(BattleSide side) const override
	{
		return subject->getBattle()->getBloodrageAdditionalRetaliations(side);
	}
	int32_t getBloodrageLowHealthIncrement(BattleSide side) const override
	{
		return subject->getBattle()->getBloodrageLowHealthIncrement(side);
	}
	int32_t getBloodragePainIncrement(BattleSide side) const override
	{
		return subject->getBattle()->getBloodragePainIncrement(side);
	}
	std::vector<PendingDemonicGateFootprint> getPendingDemonicGateFootprints(BattleSide side) const override
	{
		return subject->getBattle()->getPendingDemonicGateFootprints(side);
	}
	SylvanLuckState getSylvanLuckState(BattleSide side) const override
	{
		return subject->getBattle()->getSylvanLuckState(side);
	}
	AdverseCombatRerollState getAdverseCombatRerollState(BattleSide side) const override
	{
		return subject->getBattle()->getAdverseCombatRerollState(side);
	}
	MoraleSuppressionState getMoraleSuppressionState(BattleSide side) const override
	{
		return subject->getBattle()->getMoraleSuppressionState(side);
	}
	const RapidResponseState & getRapidResponseState(BattleSide side) const override
	{
		return subject->getBattle()->getRapidResponseState(side);
	}
	const newHorizonsCartEffects::State & getCartEffectState(BattleSide side) const override
	{
		return subject->getBattle()->getCartEffectState(side);
	}
	const ReducedExtraActivationState & getReducedExtraActivationState(BattleSide side) const override
	{
		return subject->getBattle()->getReducedExtraActivationState(side);
	}
	LuckRollRules getLuckRollRules() const override { return subject->getBattle()->getLuckRollRules(); }

	const IBonusBearer * getBonusBearer() const override;
protected:
	int heroCommandCoefficient(const JsonNode & effect, const CGHeroInstance & hero,
		int divineMandateEfficiencyBonusPercent) const override;
	TConstBonusListPtr visibleHeroBonuses(BattleSide side, const CSelector & selector, bool unstacked) const override;
	int visibleHeroMorale(BattleSide side) const override;
	Subject subject;
};
