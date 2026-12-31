/*
 * GameStatePackVisitor.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../mapObjects/ItemDay.h"
#include "../networkPacks/NetPackVisitor.h"

#include <set>

class CBonusSystemNode;
class CGameState;
class CStack;
struct Bonus;

class GameStatePackVisitor final : public ICPackVisitor
{
	void restorePreBattleState(BattleID battleID);
	bool commitDemonicGateStartAction(const StartAction & pack, CStack & source);

	/// Morale from army composition is only recomputed on army change, so it must be refreshed on gain or loss of a troop-mixing bonus
	void updateMoraleOnTroopMixingBonusChange(CBonusSystemNode * node, const Bonus & bonus);

	/// Refreshes army morale of every army of a player, for troop-mixing bonuses that are propagated to him
	void updateMoraleForPlayer(const PlayerColor & player);

	/// Equipped artifacts may allow to mix troops of different alignments (Angelic Alliance), so the same applies to changed equipment
	void updateMoraleOnArtifactChange(const ObjectInstanceID & artHolder);
private:
	CGameState & gs;
	std::set<ObjectInstanceID> spellPointHeroes;
	bool spellPointBonusGraphChanged = false;
	/// What the items of each hero with changed equipment added to Movement before the packet.
	std::map<ObjectInstanceID, newHorizonsItemDay::WornMovement> itemMovementBefore;

	void removeDefeatedHero(CGObjectInstance * obj, PlayerColor initiator);
	void applyPrevalidatedRebalanceStacks(RebalanceStacks & pack);
	/// Every packet that changes equipment calls this before the change.
	void equipmentChanges(const ObjectInstanceID & artHolder);

public:
	/// Reconcile once after the complete packet, never during a bulk equipment swap.
	void reconcileSpellPointCapacity();
	/// Takes away the Movement of removed items, once after the complete packet.
	void settleItemDay();
	bool needsSpellPointReconciliation() const
	{
		return spellPointBonusGraphChanged || !spellPointHeroes.empty();
	}
	GameStatePackVisitor(CGameState & gs)
		: gs(gs)
	{
	}

	void visitSetResources(SetResources & pack) override;
	void visitEstatesKingdomChanged(EstatesKingdomChanged & pack) override;
	void visitRecordResidualLife(RecordResidualLife & pack) override;
	void visitSetNewHorizonsSpellPractice(SetNewHorizonsSpellPractice & pack) override;
	void visitCaravanUpdate(CaravanUpdate & pack) override;
	void visitGovernorResearchChanged(GovernorResearchChanged & pack) override;
	void visitGovernorProjectChanged(GovernorProjectChanged & pack) override;
	void visitGovernorAllowanceSpent(GovernorAllowanceSpent & pack) override;
	void visitSetElementalNexusMode(SetElementalNexusMode & pack) override;
	void visitSetPrimarySkill(SetPrimarySkill & pack) override;
	void visitSetHeroExperience(SetHeroExperience & pack) override;
	void visitGiveStackExperience(GiveStackExperience & pack) override;
	void visitSetSecSkill(SetSecSkill & pack) override;
	void visitHeroVisitCastle(HeroVisitCastle & pack) override;
	void visitSetMana(SetMana & pack) override;
	void visitSetMovePoints(SetMovePoints & pack) override;
	void visitSetResearchedSpells(SetResearchedSpells & pack) override;
	void visitFoWChange(FoWChange & pack) override;
	void visitRecruitTrainedStack(RecruitTrainedStack & pack) override;
	void visitChangeStackCount(ChangeStackCount & pack) override;
	void visitSetStackType(SetStackType & pack) override;
	void visitEraseStack(EraseStack & pack) override;
	void visitSwapStacks(SwapStacks & pack) override;
	void visitInsertNewStack(InsertNewStack & pack) override;
	void visitRebalanceStacks(RebalanceStacks & pack) override;
	void visitBulkRebalanceStacks(BulkRebalanceStacks & pack) override;
	void visitGrowUpArtifact(GrowUpArtifact & pack) override;
	void visitPutArtifact(PutArtifact & pack) override;
	void visitBulkEraseArtifacts(BulkEraseArtifacts & pack) override;
	void visitBulkMoveArtifacts(BulkMoveArtifacts & pack) override;
	void visitAssembledArtifact(AssembledArtifact & pack) override;
	void visitDisassembledArtifact(DisassembledArtifact & pack) override;
	void visitDischargeArtifact(DischargeArtifact & pack) override;
	void visitHeroVisit(HeroVisit & pack) override;
	void visitNewTurn(NewTurn & pack) override;
	void visitGiveBonus(GiveBonus & pack) override;
	void visitChangeObjPos(ChangeObjPos & pack) override;
	void visitPlayerEndsTurn(PlayerEndsTurn & pack) override;
	void visitPlayerEndsGame(PlayerEndsGame & pack) override;
	void visitRemoveBonus(RemoveBonus & pack) override;
	void visitRemoveObject(RemoveObject & pack) override;
	void visitTryMoveHero(TryMoveHero & pack) override;
	void visitNewStructures(NewStructures & pack) override;
	void visitRazeStructures(RazeStructures & pack) override;
	void visitSetAvailableCreatures(SetAvailableCreatures & pack) override;
	void visitSetHeroesInTown(SetHeroesInTown & pack) override;
	void visitHeroRecruited(HeroRecruited & pack) override;
	void visitGiveHero(GiveHero & pack) override;
	void visitSetObjectProperty(SetObjectProperty & pack) override;
	void visitSetScriptVariable(SetScriptVariable & pack) override;
	void visitSetQuestHint(SetQuestHint & pack) override;
	void visitHeroLevelUp(HeroLevelUp & pack) override;
	void visitHeroLevelGained(HeroLevelGained & pack) override;
	void visitHeroChoiceUpdate(HeroChoiceUpdate & pack) override;
	void visitHeroMasteryDialog(HeroMasteryDialog & pack) override;
	void visitHeroCommandEnhancementDialog(HeroCommandEnhancementDialog & pack) override;
	void visitHeroPerkChosen(HeroPerkChosen & pack) override;
	void visitHeroMasteryOffer(HeroMasteryOffer & pack) override;
	void visitHeroMasteryChosen(HeroMasteryChosen & pack) override;
	void visitHeroCommandProgression(HeroCommandProgression & pack) override;
	void visitHeroCommandEnhancementChosen(HeroCommandEnhancementChosen & pack) override;
	void visitHeroChampionClassDialog(HeroChampionClassDialog & pack) override;
	void visitHeroChampionClassChosen(HeroChampionClassChosen & pack) override;
	void visitCommanderLevelUp(CommanderLevelUp & pack) override;
	void visitBattleStart(BattleStart & pack) override;
	void visitBattleSetActiveStack(BattleSetActiveStack & pack) override;
	void visitBattleCrisisCommandChanged(BattleCrisisCommandChanged & pack) override;
	void visitBattleTriggerEffect(BattleTriggerEffect & pack) override;
	void visitBattleAttack(BattleAttack & pack) override;
	void visitBattleSpellCast(BattleSpellCast & pack) override;
	void visitSetStackEffect(SetStackEffect & pack) override;
	void visitStacksInjured(StacksInjured & pack) override;
	void visitBattleUnitsChanged(BattleUnitsChanged & pack) override;
	void visitBattleObstaclesChanged(BattleObstaclesChanged & pack) override;
	void visitBattleStackMoved(BattleStackMoved & pack) override;
	void visitCatapultAttack(CatapultAttack & pack) override;
	void visitBattleStructureRepaired(BattleStructureRepaired & pack) override;
	void visitPlayerStartsTurn(PlayerStartsTurn & pack) override;
	void visitNewObject(NewObject & pack) override;
	void visitSetAvailableArtifacts(SetAvailableArtifacts & pack) override;
	void visitSetMerchantReservation(SetMerchantReservation & pack) override;
	void visitSetHouseOfWisdomScrolls(SetHouseOfWisdomScrolls & pack) override;
	void visitSetNewHorizonsAdventureSpellUnlock(SetNewHorizonsAdventureSpellUnlock & pack) override;
	void visitSetNewHorizonsAdventureSpellState(SetNewHorizonsAdventureSpellState & pack) override;
	void visitSetNewHorizonsCastleGateState(SetNewHorizonsCastleGateState & pack) override;
	void visitSetNewHorizonsForcedMarchState(SetNewHorizonsForcedMarchState & pack) override;
	void visitSetNewHorizonsMusterState(SetNewHorizonsMusterState & pack) override;
	void visitSetNewHorizonsLearningMentorState(SetNewHorizonsLearningMentorState & pack) override;
	void visitSetNewHorizonsScholarMeeting(SetNewHorizonsScholarMeeting & pack) override;
	void visitSetNewHorizonsSageGuildVisit(SetNewHorizonsSageGuildVisit & pack) override;
	void visitSetNewHorizonsDiplomacyState(SetNewHorizonsDiplomacyState & pack) override;
	void visitSetNewHorizonsDemonicReserve(SetNewHorizonsDemonicReserve & pack) override;
	void visitLowerStackMarchLeft(LowerStackMarchLeft & pack) override;
	void visitSetPortalDwellingSource(SetPortalDwellingSource & pack) override;
	void visitEntitiesChanged(EntitiesChanged & pack) override;
	void visitSetCommanderProperty(SetCommanderProperty & pack) override;
	void visitAddQuest(AddQuest & pack) override;
	void visitInfoWindow(InfoWindow & pack) override;
	void visitChangeFormation(ChangeFormation & pack) override;
	void visitChangeTactics(ChangeTactics & pack) override;
	void visitChangeOpeningStance(ChangeOpeningStance & pack) override;
	void visitChangeTownName(ChangeTownName & pack) override;
	void visitChangeSpells(ChangeSpells & pack) override;
	void visitSetAvailableHero(SetAvailableHero & pack) override;
	void visitChangeObjectVisitors(ChangeObjectVisitors & pack) override;
	void visitChangeArtifactsCostume(ChangeArtifactsCostume & pack) override;
	void visitHeroOutfitChanged(HeroOutfitChanged & pack) override;
	void visitNewArtifact(NewArtifact & pack) override;
	void visitBattleUpdateGateState(BattleUpdateGateState & pack) override;
	void visitPlayerCheated(PlayerCheated & pack) override;
	void visitDaysWithoutTown(DaysWithoutTown & pack) override;
	void visitStartAction(StartAction & pack) override;
	void visitEndAction(EndAction & pack) override;
	void visitBattleNormalActivationCompleted(BattleNormalActivationCompleted & pack) override;
	void visitBattleHeroOrderStateChanged(BattleHeroOrderStateChanged & pack) override;
	void visitBattleDivineMandateRecipientsChanged(BattleDivineMandateRecipientsChanged & pack) override;
	void visitBattleDemonicGatingStateChanged(BattleDemonicGatingStateChanged & pack) override;
	void visitBattleAdverseRerollStateChanged(BattleAdverseRerollStateChanged & pack) override;
	void visitBattleMoraleSuppressionStateChanged(BattleMoraleSuppressionStateChanged & pack) override;
	void visitBattleRapidResponseStateChanged(BattleRapidResponseStateChanged & pack) override;
	void visitBattleCartEffectStateChanged(BattleCartEffectStateChanged & pack) override;
	void visitBattleStalemateStateChanged(BattleStalemateStateChanged & pack) override;
	void visitBattleReducedExtraActivationStateChanged(BattleReducedExtraActivationStateChanged & pack) override;
	void visitSetElementalAttunementState(SetElementalAttunementState & pack) override;
	void visitSetSpellResponseState(SetSpellResponseState & pack) override;
	void visitSetArmorerDefiantState(SetArmorerDefiantState & pack) override;
	void visitSetOverwhelmingFormulaState(SetOverwhelmingFormulaState & pack) override;
	void visitSetBattlecraftMasteryAward(SetBattlecraftMasteryAward & pack) override;
	void visitSetRewardableConfiguration(SetRewardableConfiguration & pack) override;
	void visitBattleSetStackProperty(BattleSetStackProperty & pack) override;
	void visitBattleNextRound(BattleNextRound & pack) override;
	void visitBattleDeploymentPhaseChanged(BattleDeploymentPhaseChanged & pack) override;
	void visitBattleCancelled(BattleCancelled & pack) override;
	void visitTournamentFightEnded(TournamentFightEnded & pack) override;
	void visitBattleResultsApplied(BattleResultsApplied & pack) override;
	void visitBattleEnded(BattleEnded & pack) override;
	void visitBattleResultAccepted(BattleResultAccepted & pack) override;
	void visitTurnTimeUpdate(TurnTimeUpdate & pack) override;
};

class DLL_LINKAGE BattleStatePackVisitor final : public ICPackVisitor
{
	IBattleState & battleState;
public:
	void visitBattleNormalActivationCompleted(BattleNormalActivationCompleted & pack) override;
	explicit BattleStatePackVisitor(IBattleState & battleState)
		:battleState(battleState)
	{}

	void visitSetStackEffect(SetStackEffect & pack) override;
	void visitStacksInjured(StacksInjured & pack) override;
	void visitBattleUnitsChanged(BattleUnitsChanged & pack) override;
	void visitBattleObstaclesChanged(BattleObstaclesChanged & pack) override;
	void visitCatapultAttack(CatapultAttack & pack) override;
	void visitBattleStructureRepaired(BattleStructureRepaired & pack) override;
	void visitBattleStackMoved(BattleStackMoved & pack) override;
	void visitBattleHeroOrderStateChanged(BattleHeroOrderStateChanged & pack) override;
	void visitBattleDeploymentPhaseChanged(BattleDeploymentPhaseChanged & pack) override;
	void visitBattleAdverseRerollStateChanged(BattleAdverseRerollStateChanged & pack) override;
	void visitBattleMoraleSuppressionStateChanged(BattleMoraleSuppressionStateChanged & pack) override;
	void visitBattleRapidResponseStateChanged(BattleRapidResponseStateChanged & pack) override;
	void visitBattleCartEffectStateChanged(BattleCartEffectStateChanged & pack) override;
	void visitBattleStalemateStateChanged(BattleStalemateStateChanged & pack) override;
	void visitBattleReducedExtraActivationStateChanged(BattleReducedExtraActivationStateChanged & pack) override;
	void visitSetElementalAttunementState(SetElementalAttunementState & pack) override;
	void visitSetSpellResponseState(SetSpellResponseState & pack) override;
	void visitSetArmorerDefiantState(SetArmorerDefiantState & pack) override;
	void visitSetOverwhelmingFormulaState(SetOverwhelmingFormulaState & pack) override;
	void visitSetBattlecraftMasteryAward(SetBattlecraftMasteryAward & pack) override;
};
