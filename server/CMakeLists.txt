set(vcmiservercommon_SRCS
		CommandArmyAdmission.cpp
		HardLeadershipGate.cpp
		HeroOutfitCommands.cpp
		StackPrimitives.cpp
		HardLeadershipTransfers.cpp
		LegacyArmyJoin.cpp
		StdInc.cpp

		battles/BattleActionProcessor.cpp
		battles/BattleTentRiders.cpp
		battles/FirstAidTentTreatment.cpp
		battles/TentActionAnimations.cpp
		battles/TentMultiTargetExecution.cpp
		battles/SupportMachineSalvage.cpp
		battles/BattleOrderIssuance.cpp
		battles/BattlePassiveDivineMandate.cpp
		battles/BattleConsecratedArms.cpp
		battles/CreatureAbilityApplication.cpp
		battles/BattleDemonicGatingAction.cpp
		battles/BattleDemonicGatingArrival.cpp
	battles/BattleCreatureBurn.cpp
	battles/BattleCreatureBurn.h
	battles/SupportMachineSalvage.h
	battles/BattleElementalTides.cpp
	battles/BattleElementalTides.h
		battles/BattleCartEffects.cpp
		battles/BattleCartIgnition.cpp
	battles/BattleToxicSting.cpp
		battles/BattleCartEffects.h
		battles/BattleCartIgnition.h
	battles/BattleToxicSting.h
	battles/BattleVoluntaryMovementHistory.cpp
	battles/BattleVoluntaryMovementHistory.h
	battles/BattlePrimaryStrikeMetadata.cpp
	battles/BattleFlyingMovement.cpp
		battles/CreatureSpellActions.cpp
		battles/BattleAttackCasting.cpp
		battles/BattlePetrifyingBlood.cpp
		battles/BattleSylvanStrikeAftermath.cpp
		battles/BattleCreatureKillRewards.cpp
		battles/BattleFocusMagic.cpp
		battles/BattleWaitState.cpp
		battles/DreadCavalryAction.cpp
		battles/MeleeMovementContinuation.cpp
		battles/BattleSecretTunnel.cpp
		battles/MeleeContinuationRequest.cpp
		battles/HeroOrderLog.cpp
		battles/FrozenAttackResolution.cpp
		battles/NewHorizonsManaLeeches.cpp
		battles/NewHorizonsSerpentsEmbrace.cpp
	battles/BattleLastStandDamage.cpp
	battles/BattlePrimaryStrikeAftermath.cpp
	battles/BattlePrimaryAftermathPublication.cpp
	battles/BattlePrimaryAftermathPublication.h
	battles/BattleSpecialtyProcs.cpp
	battles/BattleSpecialtyAttackControllers.cpp
	battles/BattleSpecialtyAttackControllers.h
	battles/BattleStormHerald.cpp
	battles/BattleRangedAttack.cpp
	battles/BattleRelentlessBarrage.cpp
	battles/BattleVolleyCommand.cpp
	battles/BattleCastleSpecialtyCasts.cpp
	battles/BattleRampartSpecialtyCasts.cpp
	battles/BattleOpeningSpells.cpp
	battles/BattleInfernoSpecialtyCasts.cpp
	battles/BattleDungeonRewards.cpp
	battles/BattleFortressSpecialties.cpp
	battles/BattleImmortalFleshPresentation.cpp
	battles/BattleBeastCasualties.cpp
	battles/BattleBeastEffects.cpp
	battles/BattleBroodArrival.cpp
	battles/BattleLivingStone.cpp
	battles/BattleCasualties.cpp
	battles/BattleAcademySpecialties.cpp
	battles/BattleInfernoRewards.cpp
	battles/BattleInfernoRewards.h
	battles/StrongholdVictoryRewards.cpp
	battles/StrongholdVictoryRewards.h
	battles/BattleRampartSpecialtyCasts.h
	battles/BattleInfernoSpecialtyCasts.h
	battles/BattleDungeonRewards.h
	battles/BattleFortressSpecialties.h
	battles/BattleImmortalFleshPresentation.h
	battles/BattleBeastCasualties.h
	battles/BattleBeastEffects.h
	battles/BattleBroodArrival.h
	battles/BattleLivingStone.h
	battles/BattleResultCreatureState.h
	battles/WinnerArmy.h
	battles/BattleAcademySpecialties.h
	battles/BattlePrimaryAttackCasting.cpp
	battles/BattleStunActivation.cpp
	battles/BattleActivationDispatch.cpp
	battles/BattleSpecialtyProcs.h
	battles/BattlePurifyAction.cpp
	battles/BattleMeleeSpecialtyCompletion.cpp
	battles/BattleRoundHealing.cpp
	battles/BattlecraftMasteryAward.cpp
	battles/BattleActivationEffects.cpp
	battles/BattleMaintenanceRecovery.cpp
	battles/BattleRangedFollowup.cpp
	battles/BattleBallistaPerks.cpp
	battles/BattleDefendAction.cpp
	battles/BattleOpportunityAttack.cpp
	battles/NewHorizonsParalyzingGaze.cpp
	battles/NewHorizonsAerialSupremacy.cpp
		battles/BattleEnchantedAttack.cpp
		battles/DefiantDenial.cpp
		battles/NoQuarterAftermath.cpp
		battles/NewHorizonsLivingInferno.cpp
		battles/BattleFlowProcessor.cpp
		battles/BattleStalemateRule.cpp
		battles/BattleProcessor.cpp
		battles/BattleRejectedActionRecovery.cpp
		battles/BattleWisdomRecovery.cpp
	battles/BattleResultProcessor.cpp
		battles/NewHorizonsWellspringRecovery.cpp
		battles/NewHorizonsRaisedArmy.cpp
		battles/NewHorizonsNecromancyDelivery.cpp
		battles/NewHorizonsNecromancyResolution.cpp
		battles/NewHorizonsNecromancyRecovery.cpp
		battles/PhysicalAfflictionEffectPreparation.cpp

		queries/BattleQueries.cpp
		queries/CQuery.cpp
		queries/MapEventQuery.cpp
		queries/MapQueries.cpp
		queries/HeroLevelUpOffer.cpp
		queries/FourOfferProgressionChoice.cpp
		queries/VisitQueries.cpp
		queries/QueriesProcessor.cpp

		processors/HeroPoolProcessor.cpp
		processors/ForcedMarchWeek.cpp
		processors/PatronessVisit.cpp
		processors/NewTurnProcessor.cpp
		processors/TownRecruitmentGrowth.cpp
		processors/DwellingRecruitmentGrowth.cpp
		processors/NeutralTownGarrison.cpp
		processors/PlayerMessageProcessor.cpp
		processors/PlayerMessageLeadershipCheat.cpp
		processors/TurnOrderProcessor.cpp
		processors/TournamentProcessor.cpp
		processors/TournamentReturn.cpp

		CGameHandler.cpp
		SpellLearningRewards.cpp
		CaravanDispatch.cpp
		CaravanMovement.cpp
		CaravanPublication.cpp
		CreatureRecruitment.cpp
		CreatureRewardTransfer.cpp
		NeutralMonsterPopulation.cpp
		HeroLevelProgression.cpp
		StackArrangement.cpp
		MarchLeftLimits.cpp
		ArtifactPurchases.cpp
		HeroLevelUpPreparation.cpp
		HeroSkillProgression.cpp
		RecruitmentCommit.cpp
		RecruitmentCommit.h
		processors/NewTurnEconomy.cpp
		EstatesAdministration.cpp
		GovernorResearch.cpp
		GovernorResearchPacks.cpp
		GovernorProjectPacks.cpp
		ElementalNexusPacks.cpp
		NeutralArmyPacks.cpp
		GovernorProjects.cpp
		GovernorFactionProjectService.cpp
		GovernorFactionProjectService.h
		GovernorProjectService.cpp
		GovernorProjectService.h
		GovernorExpansionService.cpp
		GovernorFactionService.cpp
		TownSpecializationVisit.cpp
		TownSpecializationVisit.h
		GovernorExpansionService.h
		ItemVisits.h
		GovernorFactionService.h
		TownSpellTeaching.cpp
		HeroChoiceProgression.cpp
		NewHorizonsLearningMentor.cpp
		NewHorizonsScholar.cpp
		GlobalLobbyProcessor.cpp
		ServerSpellCastEnvironment.cpp
		CVCMIServer.cpp
		ClientPackPublication.cpp
		BattleUnitsChangedInput.cpp
		PreparedBattlePublication.cpp
		PreparedBattleWorldPublication.cpp
		PreparedBattleWorldPublicationFactory.cpp
		NetPacksServer.cpp
		NetPacksLobbyServer.cpp
	LobbyExtraOptions.cpp
		TurnTimerHandler.cpp
		TurnStartVisitScheduler.cpp
	battles/ItemRoundEffects.cpp
	battles/BattleRoundEntangle.cpp
	battles/ItemOpenings.cpp
	battles/ItemVictoryRewards.cpp
		ItemVisits.cpp
	battles/ItemFallenEnemies.cpp
		LentPerkChoice.cpp
		processors/WeeklyDeliveryReport.cpp
)

set(vcmiservercommon_HEADERS
		processors/WeeklyDeliveryReport.h
		CommandArmyAdmission.h
		HardLeadershipGate.h
		StdInc.h

		battles/BattleTentRiders.h
		battles/TentActionAnimations.h
		battles/TentMultiTargetExecution.h
		battles/BattleActionProcessor.h
		battles/BattlePetrifyingBlood.h
		battles/BattleSylvanStrikeAftermath.h
		battles/BattleCreatureKillRewards.h
		battles/BattleFocusMagic.h
		battles/BattleWaitState.h
		battles/DreadCavalryAction.h
		battles/HeroOrderLog.h
		battles/FrozenAttackResolution.h
		battles/NewHorizonsManaLeeches.h
		battles/NewHorizonsSerpentsEmbrace.h
	battles/BattleLastStandDamage.h
	battles/BattleConsecratedArms.h
	battles/CreatureAbilityApplication.h
	battles/BattlePrimaryStrikeAftermath.h
	battles/BattlePurifyAction.h
	battles/BattleMeleeSpecialtyCompletion.h
	battles/BattleRoundHealing.h
	battles/BattlecraftMasteryAward.h
	battles/BattleActivationEffects.h
	battles/BattleMaintenanceRecovery.h
	battles/BattleRangedFollowup.h
	battles/BattleBallistaPerks.h
	battles/NewHorizonsParalyzingGaze.h
		battles/BattleEnchantedAttack.h
		battles/DefiantDenial.h
		battles/NoQuarterAftermath.h
		battles/NewHorizonsLivingInferno.h
		battles/BattleFlowProcessor.h
		battles/BattleStalemateRule.h
		battles/BattleProcessor.h
		battles/BattleWisdomRecovery.h
	battles/BattleResultProcessor.h
	battles/ItemRoundEffects.h
	battles/BattleRoundEntangle.h
	battles/ItemFallenEnemies.h
	battles/ItemOpenings.h
	battles/ItemVictoryRewards.h
		battles/NewHorizonsRaisedArmy.h
		battles/NewHorizonsWellspringRecovery.h

		queries/BattleQueries.h
		queries/CQuery.h
		queries/MapEventQuery.h
		queries/MapQueries.h
		queries/HeroLevelUpOffer.h
		queries/VisitQueries.h
		queries/QueriesProcessor.h
		queries/IQueryStackListener.h

		processors/HeroPoolProcessor.h
		processors/ForcedMarchWeek.h
		processors/PatronessVisit.h
		processors/NewTurnProcessor.h
		processors/PlayerMessageProcessor.h
		processors/TurnOrderProcessor.h
		processors/TournamentProcessor.h
		processors/TournamentReturn.h

		CGameHandler.h
		NewHorizonsScholar.h
		GlobalLobbyProcessor.h
		IGameServer.h
		ServerSpellCastEnvironment.h
		CVCMIServer.h
		BattleUnitsChangedInput.h
		PreparedBattleWorldPublication.h
		LobbyNetPackVisitors.h
		ServerNetPackVisitors.h
		TurnTimerHandler.h
		TurnStartVisitScheduler.h
)

assign_source_group(${vcmiservercommon_SRCS} ${vcmiservercommon_HEADERS})

add_library(vcmiservercommon STATIC ${vcmiservercommon_SRCS} ${vcmiservercommon_HEADERS})
# Tests can embed AI object libraries directly, so server common must consume
# the core library interface without also pulling the facade and its objects.
set(vcmiservercommon_LIBS
	"$<TARGET_GENEX_EVAL:vcmiMain,$<TARGET_PROPERTY:vcmiMain,INTERFACE_LINK_LIBRARIES>>"
)

if(CMAKE_SYSTEM_NAME MATCHES FreeBSD OR HAIKU)
	list(APPEND vcmiservercommon_LIBS execinfo)
endif()

target_link_libraries(vcmiservercommon PRIVATE ${vcmiservercommon_LIBS} minizip::minizip)

target_include_directories(vcmiservercommon
	PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
	PRIVATE $<TARGET_PROPERTY:vcmiMain,INTERFACE_INCLUDE_DIRECTORIES>
)

target_compile_definitions(vcmiservercommon
	PRIVATE $<TARGET_PROPERTY:vcmiMain,INTERFACE_COMPILE_DEFINITIONS>
)

if(WIN32)
	set_target_properties(vcmiservercommon
		PROPERTIES
			OUTPUT_NAME "VCMI_vcmiservercommon"
			PROJECT_LABEL "VCMI_vcmiservercommon"
	)
	if (MINGW)
		# Link Windows system libs: WinSock2 (ws2_32)
		target_link_libraries(vcmiservercommon PRIVATE ws2_32)
	endif()
endif()

vcmi_set_output_dir(vcmiservercommon "")
enable_pch(vcmiservercommon)
nh_enable_test_unity_build(vcmiservercommon)

# Never define the test macro on the ordinary server archive or its PCH.
# Direct OBJECT linkage supplies every flow symbol to the integration executable;
# the ordinary archive's flow member is therefore not extracted there.
option(ENABLE_NH_CURE_CLIENT_INTEGRATION "Build retained real Cure callback integration client" OFF)
if(ENABLE_NH_CURE_CLIENT_INTEGRATION)
	add_library(nhCureSimulationFixture OBJECT EXCLUDE_FROM_ALL
		battles/BattleFlowProcessor.cpp tests/CureFixture.cpp
		tests/CureFixture.h tests/CureFixtureState.h)
	target_include_directories(nhCureSimulationFixture PRIVATE
		$<TARGET_PROPERTY:vcmiservercommon,INCLUDE_DIRECTORIES>)
	target_compile_definitions(nhCureSimulationFixture PRIVATE
		$<TARGET_PROPERTY:vcmiservercommon,COMPILE_DEFINITIONS> NH_CURE_SIMULATION_FIXTURE)
	target_compile_options(nhCureSimulationFixture PRIVATE
		$<TARGET_PROPERTY:vcmiservercommon,COMPILE_OPTIONS>)
	target_link_libraries(nhCureSimulationFixture PRIVATE vcmi minizip::minizip)
endif()

# Observation-only alternate flow object. Ordinary server and Cure targets keep
# their own exact sources/definitions; no test macro enters either archive/PCH.
option(ENABLE_NH_OWNED_PREPARATION_INTEGRATION "Build genuine owned-preparation client oracles" OFF)
if(ENABLE_NH_OWNED_PREPARATION_INTEGRATION)
	add_library(nhOwnedPreparationSimulationAudit OBJECT EXCLUDE_FROM_ALL
		battles/BattleFlowProcessor.cpp NetPacksLobbyServer.cpp tests/OwnedPreparationAudit.cpp
		tests/OwnedPreparationAudit.h tests/OwnedPreparationFirstWriter.cpp tests/OwnedPreparationFirstWriter.h)
	target_include_directories(nhOwnedPreparationSimulationAudit PRIVATE
		$<TARGET_PROPERTY:vcmiservercommon,INCLUDE_DIRECTORIES>)
	target_compile_definitions(nhOwnedPreparationSimulationAudit PRIVATE
		$<TARGET_PROPERTY:vcmiservercommon,COMPILE_DEFINITIONS> NH_OWNED_PREPARATION_SIMULATION_AUDIT)
	target_compile_options(nhOwnedPreparationSimulationAudit PRIVATE
		$<TARGET_PROPERTY:vcmiservercommon,COMPILE_OPTIONS>)
	target_link_libraries(nhOwnedPreparationSimulationAudit PRIVATE vcmi minizip::minizip)
endif()
