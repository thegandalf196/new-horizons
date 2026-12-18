include(GoogleTest)
include(CheckCXXCompilerFlag)
find_package(Threads REQUIRED)

option(ENABLE_NEW_HORIZONS_MANAGED_TESTS
	"Compile opt-in tests requiring an isolated registered70 profile and NH_REQUIRE_MANAGED_MISSILE_PROFILE=1" OFF)

# The production movement kernel has no resource or game-bootstrap dependency.
add_executable(nhBattleMovementSolverTest battle/BattleMovementSolverTest.cpp)
add_test(NAME nhBattleMovementSolverTest COMMAND nhBattleMovementSolverTest)
set_tests_properties(nhBattleMovementSolverTest PROPERTIES TIMEOUT 30 LABELS "battle;movement")
add_executable(nhBattleMovementCompilationTest battle/BattleMovementCompilationTest.cpp)
target_link_libraries(nhBattleMovementCompilationTest PRIVATE vcmi)
add_test(NAME nhBattleMovementCompilationTest COMMAND nhBattleMovementCompilationTest)
set_tests_properties(nhBattleMovementCompilationTest PROPERTIES TIMEOUT 60 LABELS "battle;movement")

# Pure direct-composition ownership and cache-band geometry; no SDL/game launch.
add_executable(nhPresentedCanvasStateTest ../client/tests/PresentedCanvasStateTest.cpp)
target_link_libraries(nhPresentedCanvasStateTest PRIVATE vcmi)
add_test(NAME nhPresentedCanvasStateTest COMMAND nhPresentedCanvasStateTest)
set_tests_properties(nhPresentedCanvasStateTest PROPERTIES TIMEOUT 30 LABELS "client;render")
add_executable(nhMapCacheBandsTest ../client/tests/MapCacheBandsTest.cpp)
target_link_libraries(nhMapCacheBandsTest PRIVATE vcmi)
add_test(NAME nhMapCacheBandsTest COMMAND nhMapCacheBandsTest)
set_tests_properties(nhMapCacheBandsTest PROPERTIES TIMEOUT 30 LABELS "client;render")

# Pure saved-view navigation state; no renderer or gameplay fixture implied.
add_executable(nhHeroDevelopmentNavigationTest ../client/tests/HeroDevelopmentNavigationTest.cpp)
add_test(NAME nhHeroDevelopmentNavigationTest COMMAND nhHeroDevelopmentNavigationTest)
add_executable(nhHeroMasteryDialogStateTest ../client/tests/HeroMasteryDialogStateTest.cpp)
add_test(NAME nhHeroMasteryDialogStateTest COMMAND nhHeroMasteryDialogStateTest)
add_executable(nhCommandEnhancementDialogStateTest ../client/tests/CommandEnhancementDialogStateTest.cpp)
target_compile_features(nhCommandEnhancementDialogStateTest PRIVATE cxx_std_20)
add_test(NAME nhCommandEnhancementDialogStateTest COMMAND nhCommandEnhancementDialogStateTest)
set_tests_properties(nhCommandEnhancementDialogStateTest PROPERTIES TIMEOUT 10 LABELS "nh-pure;state;command")
if(ENABLE_NH_CURE_CLIENT_INTEGRATION)
	add_executable(nhCureIntegrationBootstrapStateTest ../client/tests/CureIntegrationBootstrapStateTest.cpp)
	add_test(NAME nhCureIntegrationBootstrapStateTest COMMAND nhCureIntegrationBootstrapStateTest)
	set_tests_properties(nhCureIntegrationBootstrapStateTest PROPERTIES LABELS "nh-integration;state" TIMEOUT 10)
	add_executable(nhCureFixtureStateTest ../client/tests/CureFixtureStateTest.cpp)
	add_test(NAME nhCureFixtureStateTest COMMAND nhCureFixtureStateTest)
	set_tests_properties(nhCureFixtureStateTest PROPERTIES LABELS "nh-integration;state" TIMEOUT 10)
endif()
add_executable(nhExchangeSecondarySkillSlotsTest ../client/tests/ExchangeSecondarySkillSlotsTest.cpp)
add_test(NAME nhExchangeSecondarySkillSlotsTest COMMAND nhExchangeSecondarySkillSlotsTest)

# Pure UI-state test for the stack hover-to-panel travel grace period.
add_executable(nhStackInfoPanelHoverStateTest ../client/tests/StackInfoPanelHoverStateTest.cpp)
add_test(NAME nhStackInfoPanelHoverStateTest COMMAND nhStackInfoPanelHoverStateTest)
add_executable(nhFrozenApplicationFeedbackTest ../client/tests/FrozenApplicationFeedbackTest.cpp)
add_test(NAME nhFrozenApplicationFeedbackTest COMMAND nhFrozenApplicationFeedbackTest)
add_executable(nhBattleStackColorPresentationTest ../client/tests/BattleStackColorPresentationTest.cpp)
target_link_libraries(nhBattleStackColorPresentationTest PRIVATE vcmi)
add_test(NAME nhBattleStackColorPresentationTest COMMAND nhBattleStackColorPresentationTest)

add_executable(nhAerialSupremacyPresentationTest ../client/tests/AerialSupremacyPresentationTest.cpp)
add_test(NAME nhAerialSupremacyPresentationTest COMMAND nhAerialSupremacyPresentationTest)

# Reproduce the Academy built-town-icon load path with every scaling factor. The
# SDL dummy backend keeps the renderer bootstrap isolated from the host display.
if(TARGET vcmisdl2 AND UNIX AND NOT APPLE AND NOT ENABLE_SDL3)
	add_executable(nhAcademyBuiltIconRuntimeTest
		../client/tests/AcademyBuiltIconRuntimeTest.cpp
		../client/tests/MagiPaletteInspection.h
	)
	target_link_libraries(nhAcademyBuiltIconRuntimeTest PRIVATE vcmisdl2)
	vcmi_set_output_dir(nhAcademyBuiltIconRuntimeTest "")
	add_test(NAME nhAcademyBuiltIconRuntimeTest COMMAND nhAcademyBuiltIconRuntimeTest)
	set_tests_properties(nhAcademyBuiltIconRuntimeTest PROPERTIES
		WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
		TIMEOUT 60
		SKIP_RETURN_CODE 77
		ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;SDL_RENDER_DRIVER=software"
	)
endif()

set(VCMI_GOOGLETEST_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/googletest" CACHE PATH
	"GoogleTest source directory (bundled submodule or installed local sources)")
set(googleTest_Dir "${VCMI_GOOGLETEST_SOURCE_DIR}")
if(EXISTS "${googleTest_Dir}/CMakeLists.txt"
	AND EXISTS "${googleTest_Dir}/googletest/include/gtest/gtest.h"
	AND EXISTS "${googleTest_Dir}/googlemock/include/gmock/gmock.h")
	set(GTestSrc "${googleTest_Dir}/googletest")
	set(GMockSrc "${googleTest_Dir}/googlemock")
else()
	message(FATAL_ERROR "No complete GoogleTest sources at ${googleTest_Dir}; set VCMI_GOOGLETEST_SOURCE_DIR to a local source directory.")
endif()

set(test_SRCS
		spells/NewHorizonsMetamagicOverflowTest.cpp
		spells/OverwhelmingFormulaObstacleTest.cpp
		server/battles/NewHorizonsMetamagicOverflowPipelineTest.cpp
		bonus/OwnedFrozenScoringSourceTest.cpp
		bonus/BonusDependencyQueryFrameTest.cpp
		bonus/BonusDependencyOverlayTest.cpp
		bonus/BonusDependencyFactsTest.cpp
		bonus/BonusDependencyTerrainTest.cpp
		client/DirectionalMissileFramesTest.cpp
		client/ShieldPresentationTest.cpp
		client/BattleCountLayoutTest.cpp
		client/ConsecratedArmsPrayerChoiceTest.cpp
		client/CreatureDamagePresentationTest.cpp
		client/LeadershipEfficiencyRowTest.cpp
		client/BattleForecastBadgesTest.cpp
		client/SpellSchoolBadgeLayoutTest.cpp
		client/WarMachineShopRowLayoutTest.cpp
		client/NewHorizonsLobbyDefaultsTest.cpp
		../client/lobby/NewHorizonsLobbyDefaults.cpp
		client/CreatureAbilityGroupingTest.cpp
		client/ShortcutSharedBindingTest.cpp
		../client/gui/ShortcutHandler.cpp
		../client/battle/BattleForecastCache.cpp
		../client/battle/BattleSpellHitPreview.cpp
		server/battles/EngagementLiteralRulesTest.cpp
		client/BattleForecastCacheTest.cpp
		hero/LeadershipEfficiencyRulesTest.cpp
		server/battles/LeadershipEfficiencyBattleTest.cpp
		server/battles/CreatureSupplementalStatsTest.cpp
		server/battles/UnyieldingBonesReadoutTest.cpp
		server/battles/SethMummyCombatTest.cpp
		server/NewHorizonsSethRecruitmentTest.cpp
		../client/windows/CreatureSupplementalStats.cpp
		../client/tests/LeadershipEfficiencyBadgeTest.cpp
		../client/tests/CreaturePreviewFitTest.cpp
		../client/tests/ReachCursorTest.cpp
		../client/render/ReachCursorBody.cpp
		../client/render/ReachCursorCache.cpp
		../client/render/ReachCursorLayout.cpp
		../client/render/ReachCursorHandoff.cpp
		hero/SplitSkillOfferIntegrationTest.cpp
		hero/SkillOfferLayoutTest.cpp
		hero/StartingPerkDefaultsTest.cpp
		hero/CastleStartingProfilesTest.cpp
		hero/UnifiedSkillProgressionTest.cpp
		server/UnifiedHeroProgressionTest.cpp
		nativeDamage/NativeDamageBoundaryTest.cpp
		nativeDamage/ResistanceDamageTest.cpp
		nativeDamage/ResistanceSourcesTest.cpp
		nativeDamage/HellfireBatteryDamageTest.cpp
		server/battles/NewHorizonsHellfireBatteryTest.cpp
		battle/VokialDamagePrecisionTest.cpp
		battle/ResistanceMathTest.cpp
		battle/ResistanceMagicTest.cpp
		battle/BattleAttackInfoMagicShotTest.cpp
		battle/UnitMagicResistanceQueryRulesTest.cpp
		battle/ResistAppliedEffectsTest.cpp
		battle/ResistanceEffectsTest.cpp
		battle/ResistanceAbilityFireTest.cpp
		battle/ResistanceRulesBlockTest.cpp
		battle/DamageKindTest.cpp
		nativeDamage/PreciseOutgoingDamageTest.cpp
		hero/NewHorizonsCommandRulesTest.cpp
		hero/NewHorizonsCommandStateTest.cpp
		hero/NewHorizonsCommandPlacementTest.cpp
		hero/NewHorizonsCommandProtocolTest.cpp
		hero/NewHorizonsCommandCapabilityTest.cpp
		game/CommandNeutralWorldTest.cpp
		game/CastleStartingPackageTest.cpp
		bonus/CommandArmyBonusSerializationTest.cpp
		battle/WarfareStateTest.cpp
		battle/OrderFormationTest.cpp
		battle/CommandArmyBonusesTest.cpp
		server/battles/CommandArmyProjectionTest.cpp
		server/battles/CommandProgressionIntegrationTest.cpp
		server/battles/NewHorizonsWarfareTest.cpp
		bonus/DivinePayoutSerializationTest.cpp
		bonus/PreparedNativeBonusRuleTest.cpp
		battle/AutomaticHeroCastReceiptTest.cpp
		battle/PassiveDivineMandatePolicyTest.cpp
		battle/ConsecratedArmsRulesTest.cpp
		battle/UnitShieldStateTest.cpp
		battle/MetamagicDoubleCastStateTest.cpp
		bonus/CreatureAbilitySerializationTest.cpp
		server/battles/CreatureAbilityApplicationTest.cpp
		server/battles/ConsecratedArmsOrderTest.cpp
		server/battles/ConsecratedArmsChoiceTest.cpp
		server/battles/CastleCommandSpecialtyTest.cpp
		server/battles/CastlePrayerSpecialtyTest.cpp
		server/battles/CastlePariahTest.cpp
		server/battles/CastleFrostMantleTest.cpp
		server/battles/RampartCombatLifecycleTest.cpp
		server/battles/RampartCombatSpecialtyTest.cpp
		server/battles/NecropolisCombatSpecialtyTest.cpp
		server/battles/LifeDrainSpecialtyPreviewTest.cpp
		server/battles/DungeonCreatureSpecialtyTest.cpp
		server/battles/LongReachRetaliationPreviewTest.cpp
		server/battles/StrongholdCombatSpecialtyTest.cpp
		server/battles/StrongholdRetainedGrowthTest.cpp
		server/battles/ConfluxCombatSpecialtyTest.cpp
		server/battles/AcademyCombatSpecialtyTest.cpp
		server/battles/AstralSpellSculptorTest.cpp
		server/battles/StaffbreakerCombatTest.cpp
		server/battles/StrongholdVictoryRewardsTest.cpp
		server/battles/StrongholdRewardCompletionTest.cpp
		server/battles/NewHorizonsFortressCombatTest.cpp
		server/battles/CastleQuickStudyTest.cpp
		server/battles/MetamagicDoubleCastTest.cpp
		server/battles/MetamagicDoubleCastPerksTest.cpp
		server/battles/ConsecratedArmsLastStandTest.cpp
		server/battles/ConsecratedArmsBurnMarkTest.cpp
		server/battles/CreatureBurnRedemptionTest.cpp
		hero/ConsecratedArmsPolicyTest.cpp
		hero/CurrentFactionSkillPresentationTest.cpp
		spells/NewHorizonsMetamagicCoreTest.cpp
		server/battles/NewHorizonsMetamagicV2Test.cpp
		game/HistoricalFactionPerkRulesTest.cpp
		game/NewHorizonsPassiveFactionCaptureTest.cpp
		hero/NewHorizonsPassiveFactionPolicyTest.cpp
		server/battles/PassiveDivineActionBudgetTest.cpp
		server/battles/PassiveDivineOrderCoverageTest.cpp
		spells/NewHorizonsMetamagicMarksTest.cpp
		../client/windows/SpellbookEntryPresentation.cpp
		spells/SpellbookEntryPresentationTest.cpp
		spells/SpellbookNativeFontPresentationTest.cpp
		spells/SpellEffectPreviewTest.cpp
		server/battles/SpellbookHealingCasterBonusTest.cpp
		spells/NewHorizonsTimedUtilityTest.cpp
		spells/NewHorizonsTimedMagnitudesTest.cpp
		spells/NewHorizonsPlacementPowerTest.cpp
		spells/NewHorizonsSorceryPreviewPowerTest.cpp
		spells/NewHorizonsShadowMagnitudesTest.cpp
		spells/NewHorizonsTimedBuffMagnitudeTest.cpp
		spells/NewHorizonsStormOfDaggersDamageTest.cpp
		spells/NewHorizonsTrollSummonPowerTest.cpp
		spells/NewHorizonsRestorationPoolsTest.cpp
		spells/NewHorizonsBlessDurationTest.cpp
		spells/NewHorizonsElementalConvergencePowerTest.cpp
		# Pure queue/replay storage only; native Engine session/factories stay in client.
		../client/netlag/NetworkLagReplyState.cpp
		../client/netlag/NetworkLagRollbackCopy.cpp
		../client/netlag/PreparedNetworkLagRetirement.cpp
		../client/replay/ClientReceiveAccess.cpp
		../client/replay/PreparedClientBattleReplay.cpp
		../client/replay/PreparedClientWorldReplay.cpp
		../client/replay/PreparedConsumedBattleReply.cpp
		rmg/NewHorizonsRandomScrollTest.cpp
 		StdInc.cpp
 		main.cpp
 		CMemoryBufferTest.cpp
		serializer/JsonUpdaterTest.cpp
		serializer/SaveParityTest.cpp
		serializer/CompletedMapEventSaveTest.cpp
		serializer/BattleActionExportTest.cpp
		serializer/CurePhysicalSelectorSerializationTest.cpp
		../tools/native/BattleActionExport.cpp
		../tools/native/BattleActionExportPackets.cpp
		../tools/native/SaveParityInput.cpp
		../tools/native/SaveParityEvidence.cpp
		../tools/native/SaveParityCoverage.cpp
		serializer/BattleUnitStateCompatibilityTest.cpp
		serializer/BattlePacketReceiptCompatibilityTest.cpp
		serializer/RangedChainOriginSerializationTest.cpp
		serializer/QuestLegacyBorderSerializationTest.cpp
 		CVcmiTestConfig.cpp
 		JsonComparer.cpp
		json/GeneratedImageRecipesTest.cpp
		json/GrayscalePngPaletteTest.cpp
		json/NewHorizonsSaveDirectoryTest.cpp
		server/battles/NewHorizonsGuildSpellHelpTest.cpp
		server/battles/NewHorizonsGuildLevelZeroTest.cpp
		server/battles/NewHorizonsAreaFormulaTest.cpp

		battle/AutocombatPreferencesTest.cpp
		battle/SpellResponseStateTest.cpp
		battle/NewHorizonsCounterBatteryAITest.cpp
		battle/BattleDeploymentOrderTest.cpp
		battle/CasualtyProvenanceTest.cpp
		battle/HeroActionAllowanceStateTest.cpp
		battle/HeroOrderRecipientsTest.cpp
		battle/OrderTransitionCharacterizationTest.cpp
		battle/BattleHexTest.cpp
		battle/BattleResultReplyTest.cpp
		client/DialogGateWaitTest.cpp
		battle/BattleFieldReachabilityTest.cpp
		battle/ReachabilityLifetimeTest.cpp
		battle/BattleFormAccessibilityTest.cpp
		battle/BattleEffectExchangeTest.cpp
		battle/NewHorizonsPassThroughRangeTest.cpp
		battle/NewHorizonsBattleFormHealthTest.cpp
 		battle/CBattleInfoCallbackTest.cpp
		battle/NecropolisCombatSpecialtiesTest.cpp
		nativeDamage/AttackBaseDamageRollTest.cpp
		battle/AttackBaseDamageRangeTest.cpp
		battle/CHealthTest.cpp
		battle/CHealthValueContextTest.cpp
		battle/FocusMagicValueStateTest.cpp
		battleAI/ForecastEffectStateTest.cpp
		battleAI/ForecastEffectNativeTest.cpp
		battleAI/SearchBudgetTest.cpp
		battle/CUnitStateTest.cpp
		battle/HealingReceiptTest.cpp
		battle/NewHorizonsCartEffectsTest.cpp
		battle/IncomingHealingTest.cpp
		battle/GraveDustIdentityTest.cpp
		battle/StackEffectRefreshTest.cpp
		battle/CUnitStateLifecycleTest.cpp
		battle/TentRiderStateTest.cpp
		battle/UnitStateValueExchangeTest.cpp
		battle/UnitStateRevisionTest.cpp
		battle/PreparedStackStateTransferTest.cpp
		battle/PreparedBattleUnitRootsTest.cpp
		battle/PreparedBattleWorldCommitTest.cpp
		battle/BattleRootLifetimeTest.cpp
		battle/BattleRootCommitAdmissionTest.cpp
		battle/PreparedReplayAppendTest.cpp
		serializer/NewHorizonsSpecialtySerializationTest.cpp
		serializer/NewHorizonsOrdinaryPolicyExtensionsSerializationTest.cpp
		serializer/NewHorizonsOrdinaryPolicyRealOwnersTest.cpp
		serializer/CapturedSpecialtySnapshotFixture.h
		serializer/OrdinaryRangedPolicySerializationTest.cpp
		serializer/OrdinaryMaintenancePolicySerializationTest.cpp
		serializer/OrdinaryMachinePolicySerializationTest.cpp
		serializer/OrdinaryCombatPolicySerializationTest.cpp
		bonus/OrdinaryMeleeEffectSerializationTest.cpp
		serializer/MachineGenericBonusSerializationTest.cpp
	serializer/NecropolisSpecialtySerializationTest.cpp
		serializer/NewHorizonsManaLeechesSerializationTest.cpp
	serializer/NewHorizonsGhostUpgradeSerializationTest.cpp
	serializer/NewHorizonsPetrifyingBloodSerializationTest.cpp
	serializer/NewHorizonsLivingInfernoSerializationTest.cpp
		serializer/NewHorizonsSwampSeerSerializationTest.cpp
		serializer/NewHorizonsReclaimerSerializationTest.cpp
		serializer/NewHorizonsSkeletonRecoverySerializationTest.cpp
		serializer/RemainingSpecialtyLobbySerializationTest.cpp
		serializer/ReplayPayloadVersionTest.cpp
		serializer/ReplaySnapshotVersionTest.cpp
		serializer/ReplayDayZeroMergeTest.cpp
		client/ReplayPlannerPayloadTest.cpp
		../client/replay/ReplayPlanner.cpp
		battle/CUnitStateMagicTest.cpp
		battle/PhysicalAfflictionTest.cpp
		server/battles/PhysicalAfflictionStampingTest.cpp
		battle/NewHorizonsDebuffStatusesTest.cpp
		battle/NewHorizonsFrozenTest.cpp
		battle/NewHorizonsSerpentsEmbraceTest.cpp
		battle/NewHorizonsJabarkasSpecialtyRulesTest.cpp
		battle/NewHorizonsOrdinaryRangedPairTest.cpp
		battle/NewHorizonsMaintenanceSpecialtyTest.cpp
		battle/NewHorizonsMachineSpecialtyTest.cpp
		battle/NewHorizonsSequenceProtectionTest.cpp
		server/battles/NewHorizonsCreatureBurnTest.cpp
		battle/CreatureBurnIdentityFactsTest.cpp
		server/battles/NewHorizonsBurnProducerTest.cpp
		server/battles/NewHorizonsStingHarriersTest.cpp
		server/battles/BodyHealthLossTest.cpp
		battle/NewHorizonsReactiveDefenseTest.cpp
		server/battles/NewHorizonsSolidarityDamageTypeTest.cpp
	battle/PrismaticVanguardTest.cpp
	battle/PrismaticVanguardCoreOnlyTest.cpp
	server/battles/PrismaticVanguardProducerTest.cpp
		battle/NewHorizonsCoordinatedMarkTest.cpp
		battle/NewHorizonsAbilityChanceQueriesTest.cpp
		server/battles/NewHorizonsChargeSpecialtiesTest.cpp
		battle/InfernoStrikeDebuffTest.cpp
		battle/NewHorizonsMeleeSpecialtyTest.cpp
		server/battles/NewHorizonsSorshaDamageTypeTest.cpp
	battle/NewHorizonsParalyzingGazeTest.cpp
		battle/NewHorizonsLivingInfernoTest.cpp
		battle/FocusFireStateTest.cpp
		battle/RelentlessAssaultStateTest.cpp
		battle/HeroCommandFocusFireRulesTest.cpp
		battle/HeroCommandRevisionTest.cpp
		battle/battle_UnitTest.cpp

		bonus/BonusSystemTest.cpp
		bonus/BonusCapabilitySerializationTest.cpp
		bonus/BonusNestedCapabilitySerializationTest.cpp
	bonus/ExtendedOrdinaryBonusSerializationTest.cpp
	serializer/ExtendedOrdinaryPolicySerializationTest.cpp
		bonus/RangefinderMarkerSerializationTest.cpp
		bonus/OgreBulwarkMarkerSerializationTest.cpp
		bonus/OwnedWorldBonusSerializationTest.cpp
		bonus/BonusEvaluationContextTest.cpp
	bonus/OwnedBonusEvaluationFactsTest.cpp
	bonus/OwnedBonusPayloadsTest.cpp
	bonus/OwnedRuntimeBonusPayloadsTest.cpp
	bonus/OwnedBonusCaptureCodecTest.cpp
	bonus/OwnedRecipientBonusGraphTest.cpp
	bonus/PeerBonusDependencyClosureTest.cpp
		bonus/OwnedRecipientRootQueryTest.cpp
		battle/OwnedUnitBonusFrameTest.cpp
	battle/OwnedFrameBranchQueriesTest.cpp
	battleAI/OwnedStackQuerySourceTest.cpp
	bonus/OwnedSourceExportRoleTest.cpp
	bonus/OwnedSourceRelationRecipeTest.cpp
		battle/StackFormSourceIdentityTest.cpp
		battle/ScopedStackEffectQueriesTest.cpp
	bonus/BonusTypedContextSeamsTest.cpp
	bonus/OwnedTypedBonusFactsTest.cpp
		battle/UnitPreparationHealthBasisTest.cpp
		battle/OwnedUnitCreatureResolverTest.cpp
		battle/OwnedProspectiveCreatureMetadataTest.cpp
		battle/OwnedProspectiveCreatureDomainTest.cpp
		battle/OwnedUnitAdditionResolverTest.cpp
		battle/OwnedUnitEnvironmentTest.cpp
	battle/OwnedUnitOrderWindowsTest.cpp
		bonus/ProjectedBonusLimitationTest.cpp
		bonus/TerrainAuthorityTest.cpp
		bonus/TerrainLimiterSerializationTest.cpp
		bonus/ProjectedUnitMagicResistanceTest.cpp
		bonus/ProjectedUnitEnvironmentTest.cpp
	bonus/ProjectedBonusCleanupTest.cpp
	battle/ProjectedBattleAccessibilityTest.cpp
	bonus/ProjectedBonusRelationsTest.cpp
	bonus/ProjectedUnitInitializationTest.cpp
	bonus/ColdBonusContextTest.cpp
	bonus/ProjectedSummonHealthQueryTest.cpp
	bonus/SummonQueryTerrainTest.cpp
	battle/ProjectedUnitRemovalTest.cpp
	battle/ProjectedBattleWorldArenaTest.cpp
	battle/PlacementUpdateCacheTest.cpp
	battle/UnitUpdateAdmissionTest.cpp
	battle/ProjectedUnitTransitionTest.cpp
	battle/ProjectedUnitPacketSidecarsTest.cpp
	battle/PreparedBattleUnitSidecarsTest.cpp
	battle/ProjectedRemoveSnapshotTest.cpp
	battle/ProjectedUnitPacketWireTest.cpp
		bonus/ProjectedUnitEnvironmentHeroInputsTest.cpp
		bonus/ProjectedUnitEnvironmentFixture.h
		bonus/ProjectedBonusGraphTest.cpp
		bonus/ProjectedEffectRefreshTest.cpp
		bonus/BonusSourceRelationRecipeTest.cpp
		bonus/ProjectedDurationHistoryTest.cpp
		bonus/ProjectedFormTransitionTest.cpp
		bonus/PreparedBonusGraphFinalizationTest.cpp
		bonus/PreparedBonusGraphStorageTest.cpp
		bonus/NativeBonusGraphAccessTest.cpp
		battle/DamageCalculationTimingTest.cpp
		bonus/NativeBonusGraphAdmissionTest.cpp
		bonus/BonusStatusTagsTest.cpp
		bonus/BuiltinBonusIdentityTest.cpp
		bonus/JsonBonusSelectorTest.cpp
		bonus/JsonBonusFortressParametersTest.cpp
		bonus/NewHorizonsUnstackedBonusTest.cpp
		bonus/NewHorizonsCreatureProbabilityTest.cpp

		combatScripts/CombatScriptDescriptionTest.cpp
		spells/NewHorizonsMagicDescriptionTest.cpp

		entity/CArtifactTest.cpp
		entity/CCreatureTest.cpp
		entity/CreatureAttackSkillTest.cpp
		entity/CreatureAttackSkillDataTest.cpp
		entity/CreatureShooterAttackSkillsTest.cpp
		entity/CFactionTest.cpp
		entity/CHeroClassTest.cpp
		entity/CHeroTest.cpp
		entity/CSkillTest.cpp
		entity/CTownStructureTest.cpp

		events/ApplyDamageTest.cpp
		events/EventBusTest.cpp

		filesystem/FilesystemTest.cpp
		filesystem/CNhArtLoaderTest.cpp
		filesystem/SavegamePathTest.cpp

		game/BattleSpellCastTest.cpp
		game/GameSettingsTest.cpp
		game/NewHorizonsCombatScalarCaptureTest.cpp
		game/NewHorizonsNeutralCalibrationTest.cpp
		game/NewHorizonsNeutralArmySizeTest.cpp
		game/NewHorizonsRecruitmentGrowthTest.cpp
		game/NewHorizonsRecruitmentGrowthWorldTest.cpp
		game/NewHorizonsNeutralArmyWorldTest.cpp
		game/NeutralArmyStartOptionTest.cpp
		game/LeadershipModeStartOptionTest.cpp
		serializer/NeutralArmyStartOptionSerializationTest.cpp
		serializer/LeadershipBypassSerializationTest.cpp
		server/NeutralArmyLobbyOptionsTest.cpp
		game/HeroRecruitmentTest.cpp
		game/HeroSecondarySkillsTest.cpp
		creatures/NewHorizonsCreatureCategoryRulesTest.cpp
		creatures/NewHorizonsCreatureCategorySchemaTest.cpp
		hero/NewHorizonsPrimaryProfileTest.cpp
		hero/NewHorizonsStartingEquipmentProjectionTest.cpp
		hero/NewHorizonsPrimaryGrowthTest.cpp
		hero/NewHorizonsPrimaryScaleTest.cpp
		hero/SpellPointStateTest.cpp
		hero/SpellPointCapacityTest.cpp
		hero/SpellPointRewardTest.cpp
		hero/SpellPointPresentationTest.cpp
		client/NewHorizonsCrusadeStatusTest.cpp
		client/NewHorizonsConfusionStatusTest.cpp
		client/NewHorizonsEntangleStatusTest.cpp
		client/NewHorizonsBattleFormStatusTest.cpp
		client/NewHorizonsRealityWarpPreviewTest.cpp
		client/NewHorizonsFlankReadbackTest.cpp
		client/NewHorizonsHeroMoraleLuckReadbackTest.cpp
		hero/NewHorizonsLeadershipTest.cpp
		hero/NewHorizonsNecromancyPolicyTest.cpp
		hero/NewHorizonsSkillPresentationTest.cpp
		server/NewHorizonsSkeletonLeadershipTest.cpp
		hero/NewHorizonsMovementRulesTest.cpp
		hero/NewHorizonsMovementLevelGrowthTest.cpp
		hero/NewHorizonsVulnaviaRosterTest.cpp
		hero/NewHorizonsQuartermasterRosterTest.cpp
		hero/NewHorizonsFactionEquipmentShopTest.cpp
		hero/NewHorizonsCapabilityRulesTest.cpp
		hero/NewHorizonsMasteryRulesTest.cpp
		hero/NewHorizonsMasteryStateTest.cpp
		hero/NewHorizonsPerkRulesTest.cpp
		hero/NecropolisRetainedScalingTest.cpp
		hero/RevisedSpecialtyLevelScalingTest.cpp
		hero/CastleSpecialtyRulesTest.cpp
		hero/RampartSpecialtyRulesTest.cpp
		hero/StrongholdSpecialtyRulesTest.cpp
		hero/StrongholdLevelScalingCaptureTest.cpp
		hero/RampartStartingProfilesTest.cpp
		hero/DungeonSpecialtyRulesTest.cpp
		hero/AcademySpecialtyRulesTest.cpp
		hero/NewHorizonsInfernoAdventureSpecialtiesTest.cpp
		hero/NewHorizonsInfernoSpecialtyArtTest.cpp
		hero/NewHorizonsHoardedPowerTest.cpp
	hero/NewHorizonsHoardedPowerDailyTest.cpp
		hero/NewHorizonsDungeonAdventureSpecialtiesTest.cpp
		hero/NewHorizonsFortressRulesTest.cpp
		hero/ConfluxAdventureSpecialtiesTest.cpp
		hero/ConfluxSpecialtyUiPresentationTest.cpp
		hero/ConfluxProgressionIntegrityTest.cpp
	hero/NewHorizonsValidatedPerkRulesTest.cpp
	hero/NewHorizonsPerkOperationTest.cpp
	hero/PerkInitializationReference.cpp
		hero/NewHorizonsQuickStudyDefaultCaptureTest.cpp
		hero/NewHorizonsNecromancyCaptureTest.cpp
		hero/NewHorizonsPerkStateTest.cpp
		hero/SerializedPerkAdmissionTest.cpp
		hero/NewHorizonsPerkAvailabilityTest.cpp
		hero/HeroGrowthPerkPresentationTest.cpp
		hero/HeroClassLeanTest.cpp
		hero/NewHorizonsPerkIconPresentationTest.cpp
		hero/NewHorizonsPerkOfferWireTest.cpp
		hero/NewHorizonsLogisticsMasteryStateTest.cpp
		hero/NewHorizonsLogisticsLevelWireTest.cpp
		hero/NewHorizonsHeroRulesTest.cpp
	hero/NewHorizonsCreatureSpecialtyDefaultsTest.cpp
		hero/NewHorizonsIndividualSpecialtiesTest.cpp
		hero/NewHorizonsReclaimerRulesTest.cpp
		../client/NewHorizonsNecromancyText.cpp
	hero/NewHorizonsSchoolSpellcraftRulesTest.cpp
	hero/NewHorizonsChosenSpecialtiesTest.cpp
	hero/NewHorizonsAdditionalSpecialtiesTest.cpp
	battle/NewHorizonsManaFurnacePersistenceTest.cpp
	battle/NewHorizonsDeepTrancePersistenceTest.cpp
	hero/NewHorizonsManaFurnaceRulesTest.cpp
	hero/NewHorizonsLearningSpecialtyRulesTest.cpp
	hero/NewHorizonsRecoverySpecialtyRulesTest.cpp
	hero/NewHorizonsHerbalSurgeonRulesTest.cpp
	hero/NewHorizonsLearningExchangeRulesTest.cpp
	hero/NewHorizonsSwampSeerRulesTest.cpp
		hero/NewHorizonsSkillSpecialtyQueryTest.cpp
		hero/NewHorizonsHalonInitializationTest.cpp
		hero/NewHorizonsHeroBiographyTest.cpp
		hero/HeroTemporaryEffectsTest.cpp
		hero/HeroMetamagicPointPresentationTest.cpp
		hero/HistoricalHeroEpochFixture.h
		hero/NewHorizonsHeroRulesFixture.h
		game/AdventureRuleSnapshotTest.cpp
		game/MovementCostTest.cpp
		game/NewHorizonsLogisticsMovementPerksTest.cpp
		game/NewHorizonsMovementLevelGrowthTest.cpp
		game/NewHorizonsProtectedMobilityTest.cpp

		json/JsonTests.cpp
		modding/ContentManifestTest.cpp

		map/CMapEditManagerTest.cpp
		map/CMapFormatTest.cpp
		map/CGArtifactRegressionTest.cpp
		map/MapComparer.cpp
		map/MapScriptTest.cpp
		scripting/NativeCombatEventDispatchTest.cpp
		map/TinyH3MBuilderTest.cpp
		map/NewHorizonsStartingDevelopmentTest.cpp
		map/StrongholdStartingDevelopmentTest.cpp
		map/NewHorizonsNavigationSuccessorTest.cpp
		server/NewHorizonsStartingBookReplacementTest.cpp
		server/NewHorizonsStartingEquipmentTest.cpp
		server/GuaranteedStartingArmyTest.cpp
		server/battles/NewHorizonsRemainingSpellSpecialtyTest.cpp
		NewHorizonsHistoricalAdventurePolicyTestUtils.h
		game/NewHorizonsLighthouseDepartureFixture.h
		game/NewHorizonsLighthouseDepartureTest.cpp
		server/queries/NewHorizonsWaterWalkDayEndTest.cpp

		quest/QuestTest.cpp
		quest/QuestAssertions.cpp
		quest/QuestScenarios.cpp
		quest/CQuestLoaderTest.cpp
		quest/CQuestSeerTest.cpp
		quest/CQuestSeerMultiTest.cpp
		quest/CQuestVisibilityTest.cpp
		quest/CQuestMarkerTest.cpp
		quest/CQuestGuardTest.cpp
		quest/CQuestBorderTest.cpp
		quest/CQuestGateTest.cpp

		netpacks/NetPackFixture.cpp

		spells/AbilityCasterTest.cpp
		spells/AdventureSpellEffectTest.cpp
		spells/CSpellTest.cpp
		spells/CSpellHandlerEffectFormatTest.cpp
		modding/ScopedIdentifierTest.cpp
		spells/NewHorizonsDirectDamageTest.cpp
		spells/NewHorizonsAdventureMagicTest.cpp
		spells/NewHorizonsMagicTest.cpp
		spells/NewHorizonsVinesProjectionReceiptTest.cpp
		spells/OrientedSpellPatternTest.cpp
		spells/MagicalDamageReductionTest.cpp
		spells/NewHorizonsMagicArrowTest.cpp
		server/battles/NewHorizonsElementalAttunementCombatTest.cpp
		battle/NewHorizonsElementalAttunementTest.cpp
		battle/NewHorizonsElementalTidesTest.cpp
		server/battles/NewHorizonsElementalTidesCombatTest.cpp
		battleAI/NativeRulesResourceProjectionTest.cpp
		battleAI/AttunementAllegianceProjectionTest.cpp
		server/battles/NewHorizonsMagicArrowChargeMechanicsTest.cpp
		server/battles/NewHorizonsFiniteCommandTest.cpp
		serializer/NewHorizonsFixedOrdinaryPolicySerializationTest.cpp
		serializer/CurrentOrdinaryOwnerFixture.h
		battleAI/NativeSpecialtyProjectionTest.cpp
		battleAI/NativePassiveSpecialtyProjectionTest.cpp
		battleAI/NativeSpecialtyProcAITest.cpp
		battleAI/NativeStunProjectionTest.cpp
		nullkiller2/NewHorizonsGoldStandardAITest.cpp
		battleAI/NativeCreatureCapabilityAITest.cpp
		battleAI/BarrageProbabilityTest.cpp
		battleAI/KrellionOpportunityTest.cpp
		battleAI/RunicReflectionValueTest.cpp
		battleAI/PhysicalCleanseMobilityTest.cpp
		battleAI/BarrageValueTest.cpp
		battleAI/AttackControllerProjectionTest.cpp
		server/battles/NewHorizonsRisingTideTransitionTest.cpp
		server/battles/NewHorizonsSpecialtyRoundEventsTest.cpp
		server/battles/NewHorizonsPassiveSpecialtyTest.cpp
		server/battles/NewHorizonsSpecialtyProcTest.cpp
		server/battles/NewHorizonsAttackControllerTest.cpp
		spells/NewHorizonsRunicReflectionTest.cpp
		server/battles/NewHorizonsRunicReflectionCombatTest.cpp
		server/battles/NewHorizonsRunicPairedReflectionTest.cpp
		server/battles/NewHorizonsRunicCasterLifetimeTest.cpp
		server/battles/NewHorizonsRunicReviewRegressionTest.cpp
		server/battles/NewHorizonsTimedNumericPlanTest.cpp
		bonus/MechanicsAuthoringTest.cpp
		server/battles/PreparedPilotFixture.h
		server/battles/PreparedPilotOwnerTest.cpp
		server/battles/PreparedPilotAdmissionTest.cpp
		server/battles/RunicReflectionFixture.h
		server/battles/NewHorizonsSpecialtyProcFixture.h
		server/battles/NewHorizonsStunActivationTest.cpp
		server/battles/ActivationInputReadyTest.cpp
		server/battles/NewHorizonsStunLifetimeTest.cpp
		client/PoisonPresentationTest.cpp
		client/ThunarRangedPresentationTest.cpp
		client/StormHeraldRangedPresentationTest.cpp
		server/battles/StoneboundPeriodicDamageTest.cpp
		server/NewHorizonsGoldStandardUpgradeTest.cpp
		server/battles/NewHorizonsCreatureSpecialtyCapabilityTest.cpp
		battleAI/StoneboundPeriodicProjectionTest.cpp
		server/battles/CommittedBonusOperationsTest.cpp
		server/battles/NewHorizonsSpecialtyStrikeEventsTest.cpp
		server/battles/NewHorizonsSpecialtyEventFixture.h
	spells/NewHorizonsMagicArrowChargeTest.cpp
		spells/NewHorizonsMagicSchemaTest.cpp
		spells/NewHorizonsMagicV2RulesTest.cpp
		spells/SpellPowerCompositionTest.cpp
		spells/NewHorizonsMagicV2SchemaTest.cpp
		spells/NewHorizonsSpellAvailabilityTest.cpp
		spells/NewHorizonsModCompatibilityTest.cpp
		spells/NewHorizonsSorceryTest.cpp
		battleAI/MetamagicStochasticProjectionTest.cpp
		server/battles/NewHorizonsFocusAndRecallIntegrationTest.cpp
		spells/SpellEffectScalingProfileTest.cpp
		server/battles/NewHorizonsForceLanceAdmissionTest.cpp
		battleAI/FocusMagicProjectionTest.cpp
		spells/NewHorizonsMetamagicResolutionTest.cpp
		spells/NewHorizonsMetamagicDoubleCastTest.cpp
		server/battles/NewHorizonsMetamagicCompletionTest.cpp
		spells/effects/NewHorizonsSorceryEffectsTest.cpp
		PerkStateFixture.h
		battle/MechanicsPresenceTest.cpp
		battleAI/FlatDamageInputsTest.cpp
		battleAI/MechanicsPresenceAITest.cpp
		battleAI/UnitHotStatsAITest.cpp
		battleAI/HeroRefinementBudgetTest.cpp
		battleAI/NativeRosterDecisionProfileTest.cpp
		hero/CompiledPerkCatalogueTest.cpp
		hero/CompiledPerkLookupBenchmark.cpp
		nativeRules/CapturedRulePoolTest.cpp
		game/CaravanTest.cpp
		game/GovernorCaravanProjectsTest.cpp
		game/CaravanArmyTest.cpp
		game/CaravansMatchOptionTest.cpp
		pathfinder/CaravanRoutingTest.cpp
		serializer/CaravanStateTest.cpp
		nativeRules/CapturedMagicRulesTest.cpp
		nativeRules/CompiledDevelopmentPolicyTest.cpp
		nativeRules/CompiledDevelopmentRulesTest.cpp
		nativeRules/CompiledLeadershipRulesTest.cpp
		nativeRules/CompiledMasteryRulesTest.cpp
		nativeRules/CompiledMetamagicRulesTest.cpp
		nativeRules/CompiledRuleExecutionAuditTest.cpp
		server/battles/CompiledCreatureSpecialtyBindingTest.cpp
		server/battles/CapturedRulePersistenceTest.cpp
		battleAI/HeroSpellRefinementTest.cpp
		benchmark/NativeBenchmarkEvidence.h
		benchmark/NativeEncounterBenchmarkSupport.h
		benchmark/NativeEncounterBenchmarkTest.cpp
		benchmark/NativeWorldBenchmarkTest.cpp
		serializer/RollingReplayPolicyTest.cpp
		hero/ExclusivePerkProgressionTest.cpp
		network/NewHorizonsSorceryRetirementBoundaryTest.cpp
		battleAI/MetamagicExpectedValueTest.cpp
		battleAI/OrdinaryEffectLifetimeAITest.cpp
		spells/NewHorizonsRegenerationTest.cpp
		spells/NewHorizonsRealityWarpPlannerTest.cpp
		spells/NewHorizonsRealityWarpCollectionTest.cpp
 		spells/TargetConditionTest.cpp
		spells/TargetConditionTransferTest.cpp

		spells/effects/EffectFixture.cpp
		spells/effects/BattleFormTest.cpp
		spells/effects/OwnedBattleFormQueryTest.cpp
 		spells/effects/CatapultTest.cpp
 		spells/effects/CloneTest.cpp
 		spells/effects/DamageTest.cpp
 		spells/effects/DispelTest.cpp
 		spells/effects/HealTest.cpp
 		spells/effects/DemonSummonTest.cpp
		spells/effects/MoatTest.cpp
		spells/effects/ObstacleTest.cpp
		spells/effects/RemoveObstacleTest.cpp
		spells/effects/SacrificeTest.cpp
 		spells/effects/SummonTest.cpp
 		spells/effects/TeleportTest.cpp
 		spells/effects/TimedTest.cpp

 		spells/targetConditions/AbsoluteSpellConditionTest.cpp
 		spells/targetConditions/AbsoluteLevelConditionTest.cpp
 		spells/targetConditions/BonusConditionTest.cpp
 		spells/targetConditions/CreatureConditionTest.cpp
 		spells/targetConditions/ElementalConditionTest.cpp
 		spells/targetConditions/HealthValueConditionTest.cpp
 		spells/targetConditions/ImmunityNegationConditionTest.cpp
 		spells/targetConditions/NormalLevelConditionTest.cpp
 		spells/targetConditions/NormalSpellConditionTest.cpp
 		spells/targetConditions/ReceptiveFeatureConditionTest.cpp
		spells/targetConditions/ResistanceConditionTest.cpp
 		spells/targetConditions/SpellEffectConditionTest.cpp
 		spells/targetConditions/TargetConditionItemFixture.cpp

		server/battles/AcidBreathTest.cpp
		server/battles/BattleTestFixture.cpp
		server/battles/PacketUpdateAtomicityTest.cpp
		network/PacketUpdatePublicationTest.cpp
		network/CaravanPublicationTest.cpp
		battle/PreparedReplayBatchTest.cpp
		bonus/ReadOnlyBonusGraphParticipantTest.cpp
		client/PreparedClientBattleReplayTest.cpp
		client/PreparedClientReplaySnapshotTest.cpp
		client/PreparedClientWorldReplayTest.cpp
		client/PreparedConsumedBattleReplyTest.cpp
		client/PreparedNetworkLagRetirementTest.cpp
		network/BattleUnitsChangedInputTest.cpp
		network/PreparedRecipientPublicationTest.cpp
		network/GameConnectionSourceCapabilitiesTest.cpp
		network/PreparedWriteFailureTest.cpp
		server/battles/CombatEventTriggerTest.cpp
		server/battles/DamageCalculatorTest.cpp
		server/battles/CreatureAttackSkillDamageTest.cpp
		server/battles/DamageKindProducerTest.cpp
		server/battles/DataDefinedBonusTypeTest.cpp
		server/battles/MagicShotGroundingBonusTest.cpp
		server/battles/ResistanceMagicRowsTest.cpp
		server/battles/ResistanceAbilityDamageTest.cpp
		server/battles/ResistanceMagicShotTest.cpp
		server/battles/MagicShotForecastTest.cpp
		server/battles/MagicShotLastStandTest.cpp
		server/battles/MagicShotRainTest.cpp
		server/battles/MagicShotStrikeTest.cpp
		server/battles/MagicShotWaitTest.cpp
		server/battles/MagicShotPayloadTest.cpp
		server/battles/MagicShotRiderTest.cpp
		server/battles/MagicShotSuppressionTest.cpp
		server/battles/MagicShotLuckTest.cpp
		server/battles/ResistanceProducersTest.cpp
		server/battles/ResistanceSpellSeamTest.cpp
		server/battles/MirrorScalesAndRunicReturnTest.cpp
		server/battles/ResistanceCollectTest.cpp
		server/battles/ResistanceCreatureGrantsTest.cpp
		server/battles/ElementalProtectionTest.cpp
		server/battles/ResistanceEffectTableTest.cpp
		server/battles/ResistanceHostileEffectsTest.cpp
		server/battles/ResistanceHostileEffectsFixture.h
		server/battles/ResistanceEffectCastsTest.cpp
		server/battles/ResistanceHeroSourcesTest.cpp
		server/battles/ResistanceMigratedSourcesTest.cpp
		server/battles/ResistancePhysicalDamageTest.cpp
		server/battles/ResistanceRealCastTest.cpp
		server/battles/OptionalRegenerationIdentityTest.cpp
		server/battles/OptionalHydraIdentityTest.cpp
		server/battles/NewHorizonsMoraleActivationTest.cpp
		server/battles/NewHorizonsMoraleActivationProtocolTest.cpp
		server/battles/NewHorizonsMoraleCreatureSpellTest.cpp
		server/battles/NewHorizonsSecondWindCreatureSpellTest.cpp
		server/battles/NewHorizonsRetainedTownMechanicsTest.cpp
		server/battles/NewHorizonsSecretTunnelTest.cpp
		server/battles/NewHorizonsHoldAnchorUITest.cpp
		server/battles/DeathStareTest.cpp
		server/battles/DestructionTest.cpp
		server/battles/EnchantedTest.cpp
		server/battles/FireShieldTest.cpp
		server/battles/NewHorizonsHexOfPainTest.cpp
		server/battles/NativeTimedSiblingOrderTest.cpp
		server/battles/NewHorizonsShadowGiftTest.cpp
		server/battles/NewHorizonsPlagueTest.cpp
		server/battles/NewHorizonsPuppetMasterTest.cpp
		server/battles/NewHorizonsForcedMarchTest.cpp
		server/battles/NewHorizonsForgetfulnessTest.cpp
		server/battles/NewHorizonsSoulChainTest.cpp
		server/battles/NewHorizonsScrollCastingTest.cpp
		server/battles/NewHorizonsNaturesWrathTest.cpp
		server/battles/NewHorizonsPandemoniumTest.cpp
		server/battles/NewHorizonsPolymorphLifecycleTest.cpp
		server/battles/NewHorizonsRealityWarpTest.cpp
		server/battles/NewHorizonsPursuitMarchTest.cpp
		server/battles/NewHorizonsCutpurseCompletionTest.cpp
		server/battles/PostBattleLevelUpOrderTest.cpp
		server/battles/NewHorizonsRunningStartTest.cpp
		server/battles/ConfluxAdventureCompletionTest.cpp
		server/battles/NewHorizonsElementalRebirthTest.cpp
		server/battles/NewHorizonsNecromancyCombatTest.cpp
		server/battles/NewHorizonsElementalConvergenceTest.cpp
		server/battles/NewHorizonsRebirthChainTest.cpp
		server/battles/NewHorizonsChaplainReserveTest.cpp
		server/battles/NewHorizonsConsecratedCastingTest.cpp
		server/battles/NewHorizonsSacredCommandTest.cpp
		server/battles/NewHorizonsSacredCommandPacketsTest.cpp
		server/battles/NewHorizonsKnightlySequenceTest.cpp
		server/battles/NewHorizonsKnightlySequencePacketsTest.cpp
		server/battles/NewHorizonsMandateOfHeavenTest.cpp
		server/battles/NewHorizonsMandateOfHeavenPacketsTest.cpp
		server/battles/NewHorizonsFrailtyTest.cpp
		server/battles/LifeDrainTest.cpp
		server/battles/SoulStealTest.cpp
		server/battles/SummonGuardiansTest.cpp
		server/battles/TransmutationTest.cpp
		server/battles/WarMachineControlTest.cpp
		server/battles/AcceptedHeroSpellAllowanceTest.cpp
		server/battles/HeroCommandTest.cpp
		server/battles/NewHorizonsProtectLinkTest.cpp
		server/battles/NewHorizonsMultipleOrderPacketsTest.cpp
		server/battles/NewHorizonsMultipleOrdersTest.cpp
		server/battles/NewHorizonsDoubleCommandTest.cpp
		server/battles/NewHorizonsBattlePlanTest.cpp
		server/battles/NewHorizonsOffenseRankTest.cpp
		server/battles/NewHorizonsBreakthroughDefendReductionTest.cpp
		server/battles/NewHorizonsVengeanceTest.cpp
		server/battles/NewHorizonsCleaveTest.cpp
		server/battles/NewHorizonsVolleyForecastTest.cpp
		server/battles/EngagementMeleeForecastTest.cpp
		server/battles/EngagementCasesTest.cpp
		server/battles/EngagementCanonicalTableTest.cpp
		server/battles/EngagementRefusalTest.cpp
		server/battles/EngagementEventsTest.cpp
		server/battles/EngagementPathTest.cpp
		server/battles/EngagementServerOrderTest.cpp
		server/battles/EngagementStateGuardTest.cpp
		server/battles/EngagementContainmentSweepTest.cpp
		server/battles/EngagementFallbackPreviewTest.cpp
		server/battles/EngagementArmedGuardTest.cpp
		server/battles/EngagementThresholdServerTest.cpp
		server/battles/EngagementReactionsTest.cpp
		server/battles/EngagementSharesTest.cpp
		server/battles/CleaveStateSerializationTest.cpp
		server/battles/NewHorizonsNoQuarterTest.cpp
		server/battles/NewHorizonsDefiantTest.cpp
		server/battles/NewHorizonsRelentlessAssaultTest.cpp
		server/battles/NewHorizonsPursuitTest.cpp
		server/battles/NewHorizonsDisciplineTest.cpp
		server/battles/NewHorizonsEspritDeCorpsTest.cpp
		server/battles/HeroCommandPersistenceTest.cpp
		server/battles/HeroCommandRevisionEffectsTest.cpp
		server/battles/HeroOrderLogTest.cpp
		server/battles/HeroCommandFixtureExportTest.cpp
		server/battles/NewHorizonsDemonicGatingFixtureExportTest.cpp
		server/battles/HeroCommandRejectionTest.cpp
		server/battles/HeroCommandRejectionAtomicityTest.cpp
		server/battles/BattleResultActionAdmissionTest.cpp
		server/battles/HeroCommandEligibilityTest.cpp
		server/battles/HeroCommandCloneTest.cpp
		server/battles/FocusFireLifecycleTest.cpp
		server/battles/FocusFirePersistenceTest.cpp
		server/battles/FocusFireCompatibilityTest.cpp
		server/battles/FocusFireServerTest.cpp
		server/battles/HeroCommandTurnLifecycleTest.cpp
		server/battles/TeleporterPerkLifecycleTest.cpp
		server/battles/SelectiveDispelPerkTest.cpp
		server/battles/TemporalFieldPerkTest.cpp
		server/battles/TransfigureMatterPerkTest.cpp
		server/battles/NewHorizonsWisdomRevisionTest.cpp
		server/battles/NewHorizonsMagicStateTest.cpp
		server/battles/NewHorizonsWarMachinesPerksTest.cpp
		server/battles/NewHorizonsSpellcraftTargetDurationTest.cpp
		server/battles/NewHorizonsInfernoSpellSpecialtiesTest.cpp
		server/battles/NewHorizonsSephinrothRewardTest.cpp
		server/battles/NewHorizonsDungeonSpellSpecialtiesTest.cpp
		battleAI/HypotheticHiddenManaTest.cpp
		battleAI/HeroActionRefusalGuardTest.cpp
		server/battles/NewHorizonsZubinSpellcraftTest.cpp
		server/battles/NewHorizonsFortressAdventureSpecialtiesTest.cpp
		server/battles/NewHorizonsConfluxRetainedScalingTest.cpp
		server/battles/NewHorizonsConfluxSpellSpecialtiesTest.cpp
		server/battles/NewHorizonsCrossSchoolFormulaTest.cpp
		server/battles/NewHorizonsDefensiveSpecialtyTest.cpp
		server/battles/NewHorizonsOffensiveSpecialtyTest.cpp
		server/battles/NewHorizonsRemainingStartTest.cpp
		server/battles/NewHorizonsCoroniusHolyWrathTest.cpp
		server/battles/NewHorizonsMagicFixtureExportTest.cpp
		server/battles/NewHorizonsBloodrageUIFixtureExportTest.cpp
		server/battles/NewHorizonsSkillRewardTest.cpp
		server/battles/WitchHutVisitTest.cpp
		server/battles/NewHorizonsRewardSkillFilterTest.cpp
		server/battles/NewHorizonsSkillFeedbackTest.cpp
		server/battles/NewHorizonsSpellRewardFilterTest.cpp
		server/battles/NewHorizonsDirectDamageMechanicsTest.cpp
		server/battles/NewHorizonsChainLightningFalloffTest.cpp
		battle/BattlecraftStatusPresentationTest.cpp
		battle/BattleMoraleReadbackTest.cpp
		battle/NewHorizonsQueueActivationStatusTest.cpp
		battle/NewHorizonsOrderBadgeHelpTest.cpp
		battle/BattleLuckReadbackTest.cpp
		battle/LeadershipProposalReadbackTest.cpp
		battle/SylvanTacticsStateTest.cpp
		battle/SylvanLuckStatusPresentationTest.cpp
		battle/LuckSerendipityStateTest.cpp
		server/battles/NewHorizonsElementalOrbsTest.cpp
		server/battles/NewHorizonsCabirRepairTest.cpp
		spells/NewHorizonsIncomingElementDamageTest.cpp
		server/battles/NewHorizonsMagicResistanceTest.cpp
		server/battles/NewHorizonsCreatureSpecialtyTest.cpp
		server/battles/NewHorizonsSpecialtyArtBindingTest.cpp
		server/battles/NewHorizonsThirteenSpecialtyArtTest.cpp
		server/battles/NewHorizonsSpecialtyArtAgreementTest.cpp
		server/battles/NewHorizonsFourSpecialtyArtTest.cpp
		server/battles/NewHorizonsResourceSpecialtyArtTest.cpp
		server/battles/NewHorizonsSelectedSpecialtyArtTest.cpp
		server/battles/NewHorizonsRetainedSpecialtyArtTest.cpp
		server/battles/NewHorizonsSpecialtyCapturedPresentationTest.cpp
		server/battles/NewHorizonsCastleCreatureStatsTest.cpp
		server/battles/NewHorizonsCanonicalCreatureGrowthTest.cpp
		server/battles/NewHorizonsGlyphsSiegeDefenseTest.cpp
		server/battles/NewHorizonsWarMachineHitPointsTest.cpp
		server/battles/NewHorizonsUnmannedTowerTest.cpp
		server/battles/NewHorizonsBrimstoneSiegeTest.cpp
		server/battles/NewHorizonsDamageSpecialtyTest.cpp
		server/battles/NewHorizonsHealingSpecialtyTest.cpp
		server/battles/NewHorizonsResurrectionFoundationTest.cpp
		server/battles/NewHorizonsSkillSpecialtyTest.cpp
		server/battles/NewHorizonsArmorerSpecialtyTest.cpp
		server/battles/NewHorizonsOffenseSpecialtyTest.cpp
		server/battles/NewHorizonsArcherySpecialtyTest.cpp
		server/battles/NewHorizonsHeroSpellAccessTest.cpp
		battle/NewHorizonsMagicArrowActionTest.cpp
		battle/NewHorizonsBerserkForcedActionTest.cpp
		battle/NewHorizonsConfusionChoicesTest.cpp
		battle/NewHorizonsConfusionResolutionTest.cpp
		battle/NewHorizonsConfusionStateTest.cpp
		battle/NewHorizonsPassiveFactionStateTest.cpp
		battle/NewHorizonsForestAmbushStateTest.cpp
		server/battles/NewHorizonsForestAmbushTest.cpp
		battle/DreadCavalryStateTest.cpp
		server/battles/NewHorizonsConfusionApplicationTest.cpp
		server/battles/NewHorizonsSpellRosterContextTest.cpp
		server/battles/NewHorizonsSpellRosterConsumerTest.cpp
		server/battles/NewHorizonsSpellArraySafetyTest.cpp
		server/battles/SpellTargetIdentityTest.cpp
		server/battles/NewHorizonsSkillRewardApplicationTest.cpp
		server/battles/NewHorizonsHeroGrowthTest.cpp
		server/battles/NewHorizonsGenieSageTest.cpp
		server/battles/NewHorizonsOrdinaryStrikeSpecialtyTest.cpp
		server/battles/OrdinarySpecialtyVisibilityTest.cpp
	server/battles/NewHorizonsOrdinaryScreenAndCounterTest.cpp
	server/battles/NewHorizonsOrdinaryCreatureSpecialtyTest.cpp
		server/battles/NewHorizonsConditionalCreatureSpecialtyTest.cpp
		server/battles/NewHorizonsActivatedOrdinarySpecialtyTest.cpp
		server/battles/NewHorizonsCreatureAuraSpecialtyTest.cpp
		server/battles/NewHorizonsGenieSageArtBindingTest.cpp
		server/battles/NewHorizonsBankCreatureRewardTest.cpp
		server/battles/OwnedBonusEnvelopeSerializationTest.cpp
		server/battles/NewHorizonsStartingSkillMigrationTest.cpp
		server/battles/NewHorizonsCreatureCategoryStateTest.cpp
		server/battles/NewHorizonsCreatureCategoryLoadEntrypointTest.cpp
		server/battles/NewHorizonsCreaturePopupTextTest.cpp
		server/battles/NewHorizonsCreatureCategoryWireTest.cpp
		server/battles/NewHorizonsCreatureCategoryFixtureExportTest.cpp
		server/battles/NewHorizonsMasteryTest.cpp
		server/battles/NewHorizonsLogisticsMasteryTest.cpp
		server/battles/NewHorizonsNecromancyTest.cpp
		server/battles/HistoricalNecromancyFixture.h
		server/battles/HistoricalNecromancyFixtureData.h
		server/battles/HistoricalNecromancy087Fixture.h
		server/battles/HistoricalNecromancy087FixtureData.h
		server/battles/NewHorizonsBoneAndSteelTest.cpp
		server/battles/NewHorizonsNecromancyHellfireTest.cpp
		server/battles/NewHorizonsSkeletonNecromancyTest.cpp
		server/battles/NewHorizonsGraveKnowledgeRecoveryTest.cpp
		server/battles/NewHorizonsReclaimerTest.cpp
		server/battles/NewHorizonsReclaimerFixture.h
		server/battles/NewHorizonsBloodrageLegacyFixture.h
		server/battles/NewHorizonsBloodrageTest.cpp
		server/battles/NewHorizonsBloodragePerksTest.cpp
		server/battles/NewHorizonsBloodrageThresholdTest.cpp
		server/battles/NewHorizonsDemonicGatingTest.cpp
		server/battles/NewHorizonsTemporaryDemonicGatingTest.cpp
		server/battles/NewHorizonsBulwarkRulesTest.cpp
		server/battles/NewHorizonsBulwarkRuntimeTest.cpp
		server/battles/NewHorizonsBattlecraftTest.cpp
		server/battles/NewHorizonsBattlecraftPreemptiveStrikeTest.cpp
		server/battles/NewHorizonsOverwatchTest.cpp
		server/battles/NewHorizonsRapidResponseTest.cpp
		server/battles/NewHorizonsSeizeInitiativeTest.cpp
	server/battles/NewHorizonsCrisisCommandTest.cpp
		server/battles/NewHorizonsBattlecraftDefendLifetimeTest.cpp
		server/battles/NewHorizonsBattlefieldMasteryTest.cpp
		server/battles/NewHorizonsLastStandTest.cpp
		server/battles/NewHorizonsGuardianSpiritTest.cpp
		server/battles/NewHorizonsCommandTest.cpp
		server/battles/HeroOrderTargetRejectionTest.cpp
		server/battles/NewHorizonsCombatSkillsTest.cpp
		server/battles/NewHorizonsFormationFightingTest.cpp
		server/battles/NewHorizonsArmorerVeteranTest.cpp
		server/battles/NewHorizonsVeteranHistorySerializationTest.cpp
		server/battles/NewHorizonsBastionTest.cpp
		server/battles/NewHorizonsPhantomArmyTest.cpp
		server/battles/NewHorizonsCureTest.cpp
		server/battles/NewHorizonsCureTargetTest.cpp
		server/battles/NewHorizonsDruidConsumerTest.cpp
		server/battles/NewHorizonsIndividualSpecialtyConsumerTest.cpp
	server/battles/NewHorizonsSchoolSpellcraftConsumerTest.cpp
	server/battles/NewHorizonsFieldPhysicianTest.cpp
		server/battles/TentRiderTreatmentTest.cpp
		server/battles/NewHorizonsCartIntegrationTest.cpp
		server/battles/NewHorizonsTentTreatmentTest.cpp
		server/battles/MultiTargetTentActionsTest.cpp
	server/battles/NewHorizonsDeepTranceTest.cpp
	server/battles/BattleStalemateTest.cpp
	server/battles/NewHorizonsManaFurnaceTest.cpp
	server/battles/NewHorizonsManaLeechesTest.cpp
	server/battles/NewHorizonsSerpentsEmbraceTest.cpp
	server/battles/NewHorizonsPetrifyingBloodTest.cpp
	server/battles/GateDrawbridgeFootprintTest.cpp
	server/battles/NewHorizonsLivingInfernoTest.cpp
	server/battles/NewHorizonsDreadCavalryTest.cpp
	server/battles/NewHorizonsSoulHarvestTest.cpp
	server/battles/SoulHarvestPresentationTest.cpp
	server/battles/SoulHarvestOptionalContentTest.cpp
	server/battles/NewHorizonsParalyzingGazeTest.cpp
	server/battles/NewHorizonsAerialSupremacyTest.cpp
	server/battles/NewHorizonsBloodAerialTest.cpp
	server/battles/NewHorizonsAerialSupremacyContactTest.cpp
	server/battles/NewHorizonsAerialSupremacyGazeTest.cpp
	server/battles/NewHorizonsAerialSupremacyFixture.h
	serializer/NewHorizonsAerialSupremacySerializationTest.cpp
	server/battles/NewHorizonsMysticismRecoveryTest.cpp
		server/battles/NewHorizonsCanonicalSpellClausesSerializationTest.cpp
		server/battles/NewHorizonsImplosionTest.cpp
		server/battles/NewHorizonsTemporaryMagicDispelTest.cpp
		server/battles/NewHorizonsSorrowTest.cpp
		server/battles/NewHorizonsMassShadowTest.cpp
		server/battles/NewHorizonsMassBlessTest.cpp
		server/battles/NewHorizonsMassRegenerationTest.cpp
		battleAI/PurifyRuleFixtures.cpp
		server/battles/NewHorizonsMassSlowTest.cpp
		server/battles/NewHorizonsSlowResolvedStatsTest.cpp
		server/battles/NewHorizonsLifeDrainTest.cpp
		server/battles/NewHorizonsLifeDrainRecoveryTest.cpp
		server/battles/NewHorizonsVampirismTest.cpp
		server/battles/NewHorizonsReanimateTest.cpp
		server/battles/NewHorizonsSoulReaperTest.cpp
		server/battles/NewHorizonsDoomTest.cpp
		server/battles/NewHorizonsHolyWrathTest.cpp
		server/battles/NewHorizonsHandOfFateTest.cpp
		server/battles/NewHorizonsMisfortuneTest.cpp
		server/battles/NewHorizonsShieldOfChaosTest.cpp
		server/battles/NewHorizonsArcaneFocusTest.cpp
		server/battles/NewHorizonsGrandFormulaTest.cpp
		server/battles/NewHorizonsHolyArmorTest.cpp
		server/battles/NewHorizonsHeavenlyGaleTest.cpp
		server/battles/NewHorizonsDivineRetributionTest.cpp
		server/battles/NewHorizonsPurifyTest.cpp
		server/battles/NewHorizonsCrusadeTest.cpp
		server/battles/NewHorizonsTheChosenTest.cpp
		server/battles/NewHorizonsEntangleTest.cpp
		server/battles/NewHorizonsVengefulVinesTest.cpp
		server/battles/NewHorizonsLivingArmorTest.cpp
		server/battles/NewHorizonsSummonTrollsTest.cpp
		server/battles/NewHorizonsVerdantPrisonTest.cpp
		server/battles/SummonedCreatureHealthTerrainTest.cpp
		server/battles/NewHorizonsHydrasVitalityTest.cpp
		server/battles/IncomingRegenerationReceiptTest.cpp
	server/battles/GraveDustMutationTest.cpp
	server/battles/GraveDustActivationTest.cpp
	server/battles/GraveDustApplicationTest.cpp
	server/battles/GraveDustBodyCleanupTest.cpp
	server/battles/GraveDustPrimaryShotTest.cpp
		server/battles/NewHorizonsChaosBlinkTest.cpp
		server/battles/NewHorizonsCommandEfficiencyTest.cpp
		server/battles/NewHorizonsCombinedArmsTest.cpp
		server/battles/NewHorizonsPreparedCasterTest.cpp
		server/battles/NewHorizonsManaConservationTest.cpp
		server/battles/NewHorizonsMagicalDamageReductionTest.cpp
		server/battles/NewHorizonsSpellwardTest.cpp
		server/battles/NewHorizonsCounterpressureTest.cpp
		server/battles/NewHorizonsPreciseCastingTest.cpp
		server/battles/NewHorizonsForcedDisplacementTest.cpp
		battleAI/NewHorizonsPreciseCastingAITest.cpp
		server/battles/NewHorizonsStormOfDaggersTest.cpp
		server/battles/NewHorizonsSanctuaryTest.cpp
		server/battles/NewHorizonsSanctuaryKeeperTest.cpp
		server/battles/NewHorizonsObstacleMovementCostTest.cpp
		server/battles/NewHorizonsPassingLinesTest.cpp
		server/battles/NewHorizonsPassThroughLongReachTest.cpp
		server/battles/NewHorizonsTacticsDeploymentTest.cpp
		server/battles/NewHorizonsDeploymentOrderRuntimeTest.cpp
		server/battles/NewHorizonsCorpsePreservationTest.cpp
		server/battles/NewHorizonsRedeploymentTest.cpp
		server/battles/NewHorizonsEarthquakeTest.cpp
		battleAI/NewHorizonsEarthquakeAITest.cpp
		battleAI/NewHorizonsCreatureSiegeAITest.cpp
		server/battles/NewHorizonsHavocStructuresTest.cpp
		server/battles/NewHorizonsFriendlyFireTest.cpp
		battleAI/NewHorizonsHavocStructuresAITest.cpp
		server/battles/NewHorizonsVenomancerTest.cpp
		server/battles/NewHorizonsRegenerationTest.cpp
		server/battles/NewHorizonsBerserkProfileTest.cpp
		server/battles/NewHorizonsBerserkActivationTest.cpp
		server/battles/NewHorizonsDispelProfileTest.cpp
		server/battles/NewHorizonsChainLightningProfileTest.cpp
		server/battles/NewHorizonsBlessTest.cpp
		server/battles/NewHorizonsWarcastingTest.cpp
		server/battles/ArcaneInspirationTest.cpp
		server/NewHorizonsSkeletonTransformerTest.cpp
		battle/OverwhelmingFormulaStateTest.cpp
		battle/OverwhelmingFormulaProtocolTest.cpp
		spells/OverwhelmingFormulaDamageTest.cpp
		server/battles/OverwhelmingFormulaTest.cpp
		server/battles/WarcastingScriptSpellTest.cpp
		server/battles/NewHorizonsShroudTest.cpp
		server/battles/NewHorizonsFactionSpellDamageTest.cpp
		server/battles/NewHorizonsShroudNoEscapeTest.cpp
		server/battles/NewHorizonsEvasiveShroudTest.cpp
		server/battles/NewHorizonsAmbusherTest.cpp
		server/battles/NewHorizonsShadowAssaultTest.cpp
		server/battles/NewHorizonsNightProwlerTest.cpp
		server/battles/SylvanAllianceRulesTest.cpp
		server/battles/SylvanTactics41Test.cpp
		server/battles/SylvanAmbushTest.cpp
		server/battles/NewHorizonsSylvanTacticsTest.cpp
		server/battles/NewHorizonsSylvanLuckTest.cpp
		server/battles/NewHorizonsHeroLuckTest.cpp
		server/battles/NewHorizonsLuckSerendipityTest.cpp
		server/battles/NewHorizonsFortunesFavorTest.cpp
		server/NewHorizonsPerfectFortuneTest.cpp
		server/NewHorizonsCounterBatteryTest.cpp
		server/NewHorizonsBattlefieldMedicTest.cpp
		server/battles/NewHorizonsLuckyAimTest.cpp
		server/battles/NewHorizonsSecondChanceTest.cpp
		server/battles/NewHorizonsGamblerTest.cpp
		server/battles/NewHorizonsChainOfFortuneTest.cpp
		server/battles/NewHorizonsAdverseCombatRerollTest.cpp
		server/battles/NewHorizonsTwistRuntimeTest.cpp
		server/battles/NewHorizonsRallyTest.cpp
		server/battles/NewHorizonsUnbreakableTest.cpp
		server/battles/NewHorizonsReserveTest.cpp
		server/battles/NewHorizonsStandardBearerTest.cpp
		server/battles/NewHorizonsMoraleRulesTest.cpp
		server/battles/NewHorizonsSteadfastTest.cpp
		server/battles/NewHorizonsCommandingPresenceTest.cpp
		server/battles/NewHorizonsBloodScentTest.cpp
		server/battles/NewHorizonsElementalCounterfireTest.cpp
		server/battles/NewHorizonsInspirationalCreatureSpellTest.cpp
		server/battles/NewHorizonsRageThroughPainTest.cpp
		server/battles/NewHorizonsHoldFastTest.cpp
		server/battles/NewHorizonsFearlessTest.cpp
		server/battles/NewHorizonsSurgeonTest.cpp
		server/battles/NewHorizonsPiercingBoltsTest.cpp
		server/battles/NewHorizonsFortificationEngineerTest.cpp
		server/battles/NewHorizonsMasterGunnerTest.cpp
		server/battles/NewHorizonsQuartermasterPerksTest.cpp
		server/battles/SupportMachineMarkersTest.cpp
		server/battles/NewHorizonsTwistScriptedTest.cpp
		server/battles/NewHorizonsLandMineTest.cpp
		server/battles/NewHorizonsMineLayerTest.cpp
		server/battles/NewHorizonsQuicksandTest.cpp
		server/battles/NewHorizonsFireWallTest.cpp
		server/battles/NewHorizonsFrozenTest.cpp
		server/battles/FrozenAttackCommitCharacterizationTest.cpp
		server/battles/FrozenAttackResolutionTest.cpp
		server/battles/NewHorizonsMasteryFixtureExportTest.cpp
		server/battles/NewHorizonsConvenienceFixtureExportTest.cpp
		server/battles/NewHorizonsHeroFixtureExportTest.cpp
		server/battles/NewHorizonsSkirmisherPreviewFixtureExportTest.cpp
		server/battles/NewHorizonsHeroPositiveCueFixtureExportTest.cpp
		server/battles/NewHorizonsSpecialtyPresentationFixtureExportTest.cpp
		server/queries/QueriesProcessorTest.cpp
		server/queries/MovementQueryReadinessTest.cpp
		server/queries/NewHorizonsPerkVerticalSliceTest.cpp
		server/queries/NewHorizonsPerkRewardContextTest.cpp
		server/queries/NewHorizonsQuickStudyTest.cpp
		server/queries/NewHorizonsUniqueBuildingTrainingTest.cpp
		server/queries/NewHorizonsNecromancyAmplifierTest.cpp
		server/queries/NewHorizonsBattleScholarAcademyTest.cpp
		server/queries/NewHorizonsFountainOfFortuneTest.cpp
		server/queries/NewHorizonsCastleStablesTest.cpp
		server/queries/NewHorizonsBloodObeliskTest.cpp
		server/queries/NewHorizonsArtifactScaleTest.cpp
		server/queries/NewHorizonsMasterLogisticianTest.cpp
		server/queries/NewHorizonsSpeedArtifactTest.cpp
		server/queries/NewHorizonsConfluxGrowthTest.cpp
		server/queries/NewHorizonsMagicUniversityTest.cpp
		server/HouseOfWisdomConnoisseurTest.cpp
		server/queries/NewHorizonsAdventureSpellUnlockTest.cpp
		server/queries/NewHorizonsTownPortalMovementTest.cpp
		server/queries/NewHorizonsManaRegenerationArtifactTest.cpp
		server/queries/NewHorizonsGlyphsOfFearTest.cpp
		server/NewHorizonsEconomyTest.cpp
		server/NewHorizonsEstatesPricesTest.cpp
		hero/HistoricalLevelOfferFixture.h
		hero/PinnedStartingPerks.h
		PerkTestSetup.h
		hero/FourOfferProgressionTest.cpp
		server/EstatesHoarderQuoteTest.cpp
		server/EstatesTransactionsTest.cpp
		server/CoreStewardshipTest.cpp
		server/GovernorOnlyStewardsTest.cpp
		server/GovernorResearchFixtureExportTest.cpp
		server/GovernorJurisdictionTest.cpp
		server/GovernorProjectFixtureExportTest.cpp
		server/GovernorProjectTest.cpp
		server/GovernorHallEconomyTest.cpp
		server/GovernorTerrainEconomyTest.cpp
		server/GovernorTerrainProvisioningTest.cpp
		server/GovernorProjectExpansionTest.cpp
		server/GovernorFactionProgramTest.cpp
		server/GovernorLandUseTest.cpp
		server/GovernorFactionProjectsTest.cpp
		server/GovernorMineGuardsTest.cpp
		server/GovernorAppointmentTest.cpp
		server/GovernorsMatchOptionTest.cpp
		server/TownDevelopmentTest.cpp
		server/TownNameSpecializationsTest.cpp
		server/battles/GovernorFortificationTest.cpp
		server/GovernorResearchTest.cpp
		server/ForcedMarchSpecialtyTest.cpp
		server/RampartAdventureSpecialtyTest.cpp
		server/AcademyAdventureSpecialtyTest.cpp
		server/WellConnectedSpecialtyTest.cpp
		server/AlmsOfTheFaithfulTest.cpp
		server/FourOfferHeroProgressionTest.cpp
		server/LeadershipModeContentTest.cpp
		server/LegacyEstatesCapture.h
		server/RevisedEstatesFixture.h
		server/CastleAdventureSpecialtyFixture.h
		server/NewHorizonsEstatesPolicyTest.cpp
		server/EstatesRecruitmentQuoteTest.cpp
		server/NewHorizonsFourSkillUIFixtureExportTest.cpp
        server/NewHorizonsEstatesIncomeTest.cpp
        server/NewHorizonsEstatesMercenaryTest.cpp
        server/NewHorizonsEstatesFixture.h
		server/NewHorizonsEstatesFinancierTest.cpp
		server/NewHorizonsEstatesLandSurveyorTest.cpp
		server/NewHorizonsEstatesStewardTest.cpp
		server/NewHorizonsAcademicStudyTest.cpp
		server/queries/NewHorizonsEquipmentTransferTest.cpp
		server/queries/NewHorizonsScholarTest.cpp
		server/queries/NewHorizonsLearningExchangeTest.cpp
		server/queries/NewHorizonsSageTest.cpp
		server/queries/NewHorizonsRecruitersContactsTest.cpp
		server/NewHorizonsLearningMentorTest.cpp
		server/NewHorizonsLearningMasterTeacherTest.cpp
		server/NewHorizonsLearningFieldStudyTest.cpp
		server/battles/NewHorizonsEagleEyeTest.cpp
		server/NewHorizonsAstrologyTest.cpp
		server/NewHorizonsCastleGateTest.cpp
		server/NewHorizonsHardLeadershipTest.cpp
		server/NewHorizonsLeadershipAdmissionTest.cpp
		server/NewHorizonsMarchLeftTest.cpp
		server/DaysMarchOptionTest.cpp
		server/CurrentArmyArrangementTest.cpp
		server/NewHorizonsTownSiegeLeadershipTest.cpp
		server/NewHorizonsUpgradeLeadershipParityTest.cpp
		server/NewHorizonsBattleFormResultTest.cpp
		server/battles/NewHorizonsTombGuardTest.cpp
		server/battles/NewHorizonsNecromancyV2DeliveryTest.cpp
		hero/NewHorizonsNecromancyV2YieldTest.cpp
		server/NewHorizonsRecruitmentMusterTest.cpp
		server/NewHorizonsDiplomacyTest.cpp
		server/NewHorizonsLegendaryReputationTest.cpp
		server/NewHorizonsMercenaryAdmissionTest.cpp
		server/NewHorizonsPortalSummoningTest.cpp
		server/ConfluxFaerieNexusTest.cpp
		server/NewHorizonsDemonicReserveTest.cpp
		server/RandomArtifactPoolExclusionsTest.cpp
		server/RandomArtifactPoolConsumersTest.cpp

		texts/TextOperationsTest.cpp
		battle/CreatureContinuationUITest.cpp

		mock/BattleFake.cpp
		mock/GameHandlerTestServer.cpp
		mock/mock_IGameEventCallback.cpp
 		mock/mock_MapService.cpp
 		mock/mock_MapServiceTinyH3M.cpp
 		mock/mock_BonusBearer.cpp
		mock/mock_CPSICallback.cpp
		mock/TinyMapGameTest.cpp
		mock/TinyH3MWriter.cpp
		mock/TinyH3MBuilder.cpp
)

set(test_HEADERS
		HistoricalFactionPerkRules.h
		OverkillRandomPrayerRules.h
		ReleasedEstatesCaptures.h
		ActivatedOrdinarySpecialties.h
		battleAI/HeroActionTimingCapture.h
		battleAI/HeroQueueSelectorFixture.h
		battleAI/HeroExpectedSpellFixture.h
		battleAI/PurifyRuleFixtures.h
		battleAI/HeroQueueBonusSnapshot.h
 		StdInc.h

 		CVcmiTestConfig.h
		OriginalDataRequirement.h
		JsonComparer.h
		SpellPointTestUtils.h
		HeroLevelUpTestReplies.h
		battleAI/InitialExportWorldFixture.h
		battleAI/OriginalMeleeSequenceFixture.h
		battleAI/BattlecraftPreemptiveAIFixture.h
		battleAI/OwnedExportLifecycleFixture.h
		battleAI/LegacyOrderOracleChecks.h
		battleAI/SelectedHeroUtilityCapture.h
		battleAI/HeroActionSelectionObserver.h
		battleAI/HeroActionSelectionState.h
		battleAI/BattlecraftFutureBoundaryFixture.h
		battleAI/OwnedExportMeleeFixture.h
		battleAI/ProjectedTargetHitFixture.h
		battleAI/ScopedDamageCalculatorRegistry.h

		map/MapComparer.h

 		netpacks/NetPackFixture.h

		spells/effects/EffectFixture.h

		spells/targetConditions/TargetConditionItemFixture.h

		server/battles/BattleTestFixture.h
		server/battles/EngagementForecastFixture.h
		server/battles/MagicShotRainFixture.h
		server/battles/MagicShotStrikeFixture.h
		server/battles/MagicShotStrikeProjection.h
		server/battles/MagicShotPayloadFixture.h
		server/battles/MagicShotBattleFixture.h
		server/battles/NewHorizonsPetrifyingBloodFixture.h
		server/battles/VerdantPrisonScriptErrorCapture.h
		server/battles/FrozenAttackStageFixture.h
		server/battles/HeroCommandFixture.h
		server/battles/MetamagicDoubleCastFixture.h
		server/battles/GraveDustPrimaryShotFixture.h
		server/battles/InfernoStrikeDebuffFixture.h
		server/battles/NewHorizonsGenieSageFixture.h
		server/battles/NewHorizonsElementalTerrainFixture.h
		server/battles/FocusFireFixture.h
		server/battles/BattleStartSnapshotFixture.h

		mock/BattleFake.h
		mock/GameHandlerTestServer.h
		mock/mock_BonusBearer.h
		mock/mock_CStack.h
		mock/mock_IGameEventCallback.h
 		mock/mock_MapService.h
 		mock/mock_MapServiceTinyH3M.h
		mock/mock_BonusBearer.h
		mock/TownFake.h
		mock/TinyMapGameTest.h
		mock/TinyH3MWriter.h
		mock/TinyH3MBuilder.h

		quest/QuestTest.h
		quest/QuestAssertions.h
		quest/QuestScenarios.h
)

if(ENABLE_BATTLE_AI)
	file(GLOB_RECURSE BATTLE_AI_TEST_SRCS "../AI/BattleAI/*.cpp")
	list(FILTER BATTLE_AI_TEST_SRCS EXCLUDE REGEX ".*main\\.cpp$")
	# vcmitest recompiles these sources outside the BattleAI directory's property scope.
	if(ENABLE_NH_COMPACT_FORECAST)
		set_property(SOURCE ../AI/BattleAI/ForecastExchangeIntegration.cpp APPEND PROPERTY COMPILE_DEFINITIONS NH_COMPACT_FORECAST)
	endif()

	list(APPEND test_SRCS
		battleAI/FrozenScoringReadViewTest.cpp
		battleAI/ForecastStateTest.cpp
		battleAI/ForecastSpellPaymentTest.cpp
		battleAI/ForecastSideTestFixture.h
		battleAI/ForecastSideStateTest.cpp
		battleAI/ForecastSelectedReceiptIntegrationTest.cpp
		battleAI/ForecastReadPublicationTest.cpp
		battleAI/ForecastOverflowConsumerTest.cpp
		battleAI/ForecastNativeRetaliationForkTest.cpp
		battleAI/ForecastNativeReadWorkTest.cpp
		battleAI/ForecastNativeReadViewTest.cpp
		battleAI/ForecastNativeJoinTest.cpp
		battleAI/ForecastInertHeroMetadataTest.cpp
		battleAI/ForecastPassiveCartAdmissionTest.cpp
		battleAI/ForecastNativeAdapterTest.cpp
		battleAI/ForecastTerrainNativeIntegrationTest.cpp
		battleAI/ForecastNativeAdapterFixture.h
		battleAI/ForecastModifierOverlayBindingTest.cpp
		battleAI/ForecastModifierOriginBindingTest.cpp
		battleAI/ForecastLifecycleIntegrationTest.cpp
		battleAI/ForecastHeroActionRoutingTest.cpp
		battleAI/ForecastHeroActionAdmissionTest.cpp
		battleAI/ForecastFrozenRoleTest.cpp
		battleAI/ForecastFortificationSnapshotTest.cpp
		battleAI/ForecastFocusIntegrationTest.cpp
		battleAI/ForecastEffectConsumerTest.cpp
		battleAI/ForecastCasterFactsTest.cpp
		battleAI/ForecastAcceptedAttackIntegrationTest.cpp
		battleAI/ArcaneOverflowValueTest.cpp
		battleAI/ArcaneOverflowProjectionTest.cpp
		battleAI/MetamagicDoubleCastAITest.cpp
		battleAI/LeadershipProjectionTest.cpp
		battleAI/LeadershipDamageCacheTest.cpp
		${BATTLE_AI_TEST_SRCS}
		battleAI/CommandAuthorityProjectionTest.cpp
		battleAI/HeroicSpiritProjectionTest.cpp
		battleAI/PassiveFactionAIValueTest.cpp
		battleAI/PassiveTemporaryGatingAITest.cpp
		battleAI/PassiveDivineMandateAITest.cpp
		battleAI/ConsecratedArmsValueTest.cpp
		battleAI/ConsecratedArmsChoiceAITest.cpp
		battleAI/DispelValueTest.cpp
		battleAI/FortressSpecialtyAITest.cpp
		battleAI/InfernoSpellProjectionTest.cpp
		battleAI/NecropolisSpecialtyAITest.cpp
		battleAI/DungeonSpecialtyAITest.cpp
		battleAI/ConfluxSpecialtyAITest.cpp
		battleAI/RecoverableEvaluationTest.cpp
		server/battles/NewHorizonsAvatarOfRageTest.cpp
		server/battles/NewHorizonsBloodrageDeathPerksTest.cpp
		server/battles/NewHorizonsVeteranCohesionTest.cpp
		server/battles/NewHorizonsRoyalStandardTest.cpp
		server/battles/NewHorizonsDeepFlankTest.cpp
		server/battles/NewHorizonsEncircledDoomTest.cpp
		server/battles/NewHorizonsVanishTest.cpp
		server/battles/NewHorizonsHasteSpecialtyTest.cpp
		server/battles/NewHorizonsThantReanimateSpecialtyTest.cpp
		server/battles/NewHorizonsSharedPurposeTest.cpp
		server/battles/NewHorizonsFrailtySpecialtyTest.cpp
		server/battles/NewHorizonsRecruitmentTrainingTest.cpp
		server/battles/NewHorizonsDivineDisciplineTest.cpp
		server/battles/NewHorizonsCrownAndAltarTest.cpp
		server/battles/NewHorizonsHavocPerksTest.cpp
		server/battles/NewHorizonsPlaguebearerTest.cpp
		server/battles/NewHorizonsIronWillTest.cpp
		server/battles/NewHorizonsWarcastTest.cpp
		server/battles/NewHorizonsHeroicSpiritTest.cpp
		server/battles/NewHorizonsMercenaryCombatTest.cpp
		server/battles/NewHorizonsOpportunistTest.cpp
		battleAI/HeroCommandAITest.cpp
		battleAI/FutureAttackReactionTest.cpp
		battleAI/CanonicalOrderValueTest.cpp
		battleAI/HeroDecisionPressureTest.cpp
		battleAI/HeroOrderShortlistTest.cpp
		battleAI/SecondWindOpportunityTest.cpp
		battleAI/HeroOrderCandidatesTest.cpp
		battleAI/TheChosenValueTest.cpp
		battleAI/SpellAdmissionCharacterizationTest.cpp
		battleAI/HeroActionAdmissionTest.cpp
		battleAI/HeroActionUtilityTest.cpp
		battleAI/HeroActionSelectionTest.cpp
		battleAI/VinesCandidateValueReuseTest.cpp
		battleAI/LifeDrainCandidateValueReuseTest.cpp
		battleAI/LifeDrainCandidateValueReuseAITest.cpp
		battleAI/CreatureSpellTimingTest.cpp
		battleAI/HeroActionTimingTest.cpp
		battleAI/DamageCalculationTimingRoutingTest.cpp
		battleAI/ProtectAttackPreviewTest.cpp
		battleAI/HeroOrderEffectsProjectionTest.cpp
		battleAI/FactionRevisionProjectionTest.cpp
		battleAI/LegacyHeroOrderProjectionTest.cpp
		battleAI/BraceAttackPreviewTest.cpp
		battleAI/BracePreemptiveForecastTest.cpp
		battleAI/InitialExportWorldTest.cpp
		battleAI/MeleeExpiryOwnershipTest.cpp
		battleAI/MeleeResourceOrderTest.cpp
		battleAI/MovementBonusProvenanceTest.cpp
		battleAI/ReachabilityMapProjectionTest.cpp
		battleAI/MovementQueryCacheTest.cpp
		battleAI/MovementQueryAdmissionTest.cpp
		battleAI/MovementQueryProjectionTest.cpp
		battleAI/EnemyBypassReachabilityTest.cpp
		battleAI/DamageCacheObstacleVisibilityTest.cpp
		battleAI/CreaturePressureCachePreparationTest.cpp
		battleAI/SelectedProbeScoreTest.cpp
		battleAI/RegenerationBaselineReuseTest.cpp
		battleAI/DamageCacheAdmissionTest.cpp
		battleAI/OrdinaryDamageObservationTest.cpp
		battleAI/DamageCacheOrderStateTest.cpp
		battleAI/ExchangeInitiativeQueueTest.cpp
		battleAI/CreatureCandidateBaselineTest.cpp
		battleAI/MovementCandidateScreeningTest.cpp
		battleAI/BattleSearchPolicyTest.cpp
		battleAI/BattleAISelectionTest.cpp
		battleAI/BattleStrengthRatioTest.cpp
		battleAI/BattleAIDiagnosticAdmissionTest.cpp
		battleAI/OrdinaryStrikeEvaluatorIntegrationTest.cpp
		battleAI/ActivatedOrdinarySpecialtyAITest.cpp
		battleAI/CastleSpecialtyAITest.cpp
		battleAI/RampartSpecialtyAITest.cpp
		battleAI/AcademySpecialtyAITest.cpp
		battleAI/StrongholdCombatSpecialtyAITest.cpp
		battleAI/StaffbreakerAITest.cpp
		battleAI/DamageFinalizationParityTest.cpp
		battleAI/PrimaryFortuneProducerTest.cpp
		battleAI/AppliedStrikeFactsTest.cpp
		battleAI/BattleShroudStrikeTest.cpp
		battleAI/StackWithBonusesQueryTest.cpp
		battleAI/SelectedBonusOverlayReuseTest.cpp
		battleAI/OrdinaryMeleeRetaliationTest.cpp
		battleAI/OriginalMeleeSequenceTest.cpp
		battleAI/NewHorizonsSerpentsEmbraceAITest.cpp
		battleAI/NewHorizonsMaintenanceAITest.cpp
		battleAI/NewHorizonsMachineSpecialtyAITest.cpp
		battleAI/NewHorizonsMeleeSpecialtyAITest.cpp
		battleAI/GraveDustSnapshotTest.cpp
	battleAI/HypotheticFortificationSnapshotTest.cpp
		battleAI/OwnedBurnProjectionTest.cpp
		battleAI/NewHorizonsParalyzingGazeAITest.cpp
		battleAI/NewHorizonsPetrifyingBloodAITest.cpp
		battleAI/OwnedExportBranchQueryTest.cpp
		battleAI/OwnedExportLifecycleTest.cpp
		battleAI/OwnedExportMeleeTest.cpp
		battleAI/OwnedBraceArrivalTest.cpp
		battleAI/VisibleHeroBonusQueryTest.cpp
		battleAI/HeroCommandCoefficientInputsTest.cpp
		battleAI/RecipientMeleeInjuryTest.cpp
		battleAI/VisibleCandidateWorldTest.cpp
		battleAI/SelectedAttackReceiptTest.cpp
		battleAI/LegacyRecipientMovementTest.cpp
		battleAI/OwnedExportRoundSequenceTest.cpp
		battleAI/ProjectedTargetHitTest.cpp
		battleAI/EquipmentCartProjectionTest.cpp
		battleAI/StackEffectRemovalTest.cpp
		battleAI/HeroQueueSelectorFixture.cpp
		battleAI/HeroQueueBonusSnapshot.cpp
		battleAI/HeroQueueBonusSnapshotTest.cpp
		battleAI/HeroQueueCompletionSelectorTest.cpp
		battleAI/HeroQueueContinuationSelectorTest.cpp
		battleAI/HeroQueueOrderSelectorTest.cpp
		battleAI/HeroOrderDecisionMeasurementTest.cpp
		battleAI/HeroExpectedSpellFixture.cpp
		battleAI/HeroExpectedSpellSelectorTest.cpp
		battleAI/HeroExpectedSpellComponentTest.cpp
		battleAI/NewHorizonsGenieSupportAITest.cpp
		battleAI/NewHorizonsGenieWheelAITest.cpp
		battleAI/NewHorizonsBeneficialCreatureAITest.cpp
		battleAI/NewHorizonsWispLongReachAITest.cpp
		battleAI/NewHorizonsDoubleCommandAITest.cpp
		battleAI/NewHorizonsDivineMandateAITest.cpp
		battleAI/KnownNativeRebirthPacketTest.cpp
		battleAI/InfernoStrikeDebuffAITest.cpp
		battleAI/PrismaticVanguardAITest.cpp
		battleAI/ReactiveDefenseProjectionTest.cpp
		battleAI/NewHorizonsCoordinatedMarkAITest.cpp
		battleAI/ReactiveDefenseDirectRoutesTest.cpp
		battleAI/NewHorizonsBattlePlanAITest.cpp
		battleAI/AttackResourceProjectionTest.cpp
		battleAI/DamageReductionControlTest.cpp
		battleAI/FocusFireAITest.cpp
		battleAI/ProjectedAdditionTerrainTest.cpp
		battleAI/NewHorizonsMagicAITest.cpp
		battleAI/NewHorizonsImplosionAITest.cpp
		server/battles/NewHorizonsTeleportFreedomTest.cpp
		battleAI/NewHorizonsForgetfulnessAITest.cpp
		battleAI/NewHorizonsHolyWrathAITest.cpp
		battleAI/NewHorizonsHandOfFateAITest.cpp
		battleAI/NewHorizonsMisfortuneAITest.cpp
		battleAI/NewHorizonsShieldOfChaosAITest.cpp
		battleAI/NewHorizonsArcaneFocusAITest.cpp
		battleAI/NewHorizonsBattleFormAITest.cpp
		battleAI/NewHorizonsBerserkAITest.cpp
		battleAI/NewHorizonsPuppetMasterAITest.cpp
		battleAI/NewHorizonsHolyArmorAITest.cpp
		battleAI/NewHorizonsHeavenlyGaleAITest.cpp
		battleAI/NewHorizonsDivineRetributionAITest.cpp
		battleAI/NewHorizonsPurifyAITest.cpp
		battleAI/PurifyRuleFixturesTest.cpp
		battleAI/NewHorizonsCrusadeAITest.cpp
		battleAI/NewHorizonsEntangleAITest.cpp
		battleAI/NewHorizonsVengefulVinesAITest.cpp
		battleAI/IndividualRiderDamageIntegrationTest.cpp
		battleAI/NewHorizonsSummonTrollsAITest.cpp
		battleAI/NewHorizonsLivingArmorAITest.cpp
		battleAI/NewHorizonsVerdantPrisonAITest.cpp
		battleAI/NewHorizonsHydrasVitalityAITest.cpp
		battleAI/OptionalHydraForecastTest.cpp
		battleAI/NewHorizonsChaosBlinkAITest.cpp
		battleAI/NewHorizonsCommandEfficiencyAITest.cpp
		battleAI/NewHorizonsCombinedArmsAITest.cpp
		battleAI/NewHorizonsPreparedCasterAITest.cpp
		battleAI/NewHorizonsGrandFormulaAITest.cpp
		battleAI/NewHorizonsTomeAITest.cpp
		battleAI/NewHorizonsHeroGrowthAITest.cpp
		battleAI/NewHorizonsMasteryAttackCountTest.cpp
		battleAI/NewHorizonsLevelGrantAITest.cpp
		battleAI/NewHorizonsPlagueCompletionAITest.cpp
		battleAI/NewHorizonsPlagueActionCompletionAITest.cpp
		battleAI/NewHorizonsPlagueMovementCompletionAITest.cpp
		battleAI/NewHorizonsHexSnapshotAITest.cpp
		battleAI/NewHorizonsNaturesWrathAITest.cpp
		battleAI/NewHorizonsPandemoniumAITest.cpp
		battleAI/NewHorizonsRealityWarpAITest.cpp
		battleAI/NewHorizonsFrozenAITest.cpp
		battleAI/FrozenPredicateCharacterizationTest.cpp
		battle/NewHorizonsBattleAITimingTest.cpp
		battle/NewHorizonsBalanceDataExportTest.cpp
		battleAI/SpellTargetsEvaluatorTest.cpp
		battleAI/HypotheticCloneTest.cpp
		battleAI/HypotheticLifeDrainObservationTest.cpp
		battleAI/HypotheticTimedSpellTest.cpp
		battleAI/HypotheticObstacleTest.cpp
		battleAI/HypotheticSpellServerRouteTest.cpp
		battleAI/NewHorizonsWisdomAITest.cpp
		battleAI/ArcaneInspirationAITest.cpp
		battleAI/HypotheticWallTest.cpp
		battleAI/AttackPreviewRainTargetsTest.cpp
		battleAI/NewHorizonsSylvanTacticsAITest.cpp
		battleAI/NewHorizonsSylvanAllianceAITest.cpp
		battleAI/NewHorizonsSylvanLuckAITest.cpp
		battleAI/MagicShotStrikeAITest.cpp
		battleAI/NewHorizonsNoQuarterAITest.cpp
		battleAI/NewHorizonsRelentlessAssaultAITest.cpp
		battleAI/NewHorizonsBulwarkAITest.cpp
		battleAI/NewHorizonsBattlecraftPreemptiveStrikeAITest.cpp
		battleAI/BattlecraftFutureExchangeTest.cpp
		battleAI/NewHorizonsBattlefieldMasteryAITest.cpp
		battleAI/BattlecraftFutureBoundaryTest.cpp
		battleAI/BattlecraftFutureMultiattackExchangeTest.cpp
		battleAI/NewHorizonsLastStandAITest.cpp
		battleAI/NewHorizonsArmorerVeteranAITest.cpp
		battleAI/NewHorizonsPaviseAITest.cpp
		battleAI/NewHorizonsArcheryAITest.cpp
		battleAI/ElementalTidesAITest.cpp
		battleAI/NewHorizonsAerialSupremacyAITest.cpp
		battleAI/NewHorizonsDreadCavalryAITest.cpp
	)
endif()

if(ENABLE_NULLKILLER2_AI)
	list(APPEND test_SRCS
		nullkiller2/CaravanReinforcementTest.cpp
		nullkiller2/GovernorAdministrationAITest.cpp
		nullkiller2/LeadershipEvaluationTest.cpp
		nullkiller2/CommandArmyAdmissionTest.cpp
		nullkiller2/CommandEnhancementChoiceTest.cpp
		server/NewHorizonsMerchantPrinceTest.cpp
		nullkiller2/NewHorizonsProspectorAITest.cpp
		nullkiller2/NewHorizonsGhostUpgradeAITest.cpp
		nullkiller2/NewHorizonsRecruitmentGrowthAITest.cpp
		nullkiller2/WellConnectedAITest.cpp
		nullkiller2/RampartAdventureSpecialtyAITest.cpp
		nullkiller2/AcademyAdventureSpecialtyAITest.cpp
		nullkiller2/AdventureResourceSpecialtyAITest.cpp
		nullkiller2/WiseBenefactorAITest.cpp
		nullkiller2/ElandrisScrollPurchaseAITest.cpp
		nullkiller2/NewHorizonsSethRecruitmentAITest.cpp
		nullkiller2/NewHorizonsAcademicStudyAITest.cpp
		nullkiller2/NewHorizonsSageAITest.cpp
		nullkiller2/NewHorizonsRecruitersContactsAITest.cpp
		server/queries/NewHorizonsSwampSeerTest.cpp
		server/queries/NewHorizonsHistorianRewardTest.cpp
		server/queries/NewHorizonsArchivistTest.cpp
		nullkiller2/AIUtilityTest.cpp
		battleAI/NewHorizonsElementalOrbAITest.cpp
		nullkiller2/Analyzers/HeroManagerTest.cpp
		nullkiller2/QuickStudyOfferStateTest.cpp
		nullkiller2/QuickStudyDecisionTest.cpp
		nullkiller2/QuickStudyCallbackIntegrationTest.cpp
		nullkiller2/Analyzers/ObjectClusterizerTest.cpp
		nullkiller2/Behaviors/DefenceBehaviorTest.cpp
		nullkiller2/Behaviors/EscapeBehaviorTest.cpp
		nullkiller2/Behaviors/ExplorationBehaviorTest.cpp
		nullkiller2/Behaviors/GatherArmyBehaviorTest.cpp
		nullkiller2/Behaviors/RecruitHeroBehaviorTest.cpp
		nullkiller2/Engine/PriorityEvaluatorTest.cpp
		nullkiller2/Engine/TaskFailureTest.cpp
		nullkiller2/Goals/HeroChainSourceAnchorTest.cpp
		nullkiller2/Goals/RouteActorLossTest.cpp
		nullkiller2/Engine/NewHorizonsLogisticsMovementAITest.cpp
		nullkiller2/Engine/NewHorizonsLighthouseDepartureAITest.cpp
		nullkiller2/NewHorizonsTravelLandingAITest.cpp
		nullkiller2/NewHorizonsTravelRoundTripAITest.cpp
		nullkiller2/Engine/NewHorizonsForcedMarchAITest.cpp
		nullkiller2/Goals/BuyArmyTest.cpp
		nullkiller2/Goals/CompositionTest.cpp
		nullkiller2/Goals/ExploreNeighbourTileTest.cpp
		nullkiller2/ArmyFormationLeadershipTest.cpp
		nullkiller2/ArmyExchangeExecutionTest.cpp
		nullkiller2/Helpers/GarrisonPreparationTest.cpp
		nullkiller2/AdventureSpellExecutionTest.cpp
		nullkiller2/EspritDeCorpsArmySelectionTest.cpp
		nullkiller2/Helpers/RouteActorObservationTest.cpp
		nullkiller2/Helpers/RouteMovementRefusalTest.cpp
		nullkiller2/Helpers/AIStatusRequestBarrierTest.cpp
		nullkiller2/Helpers/ExplorationHelperTest.cpp
		nullkiller2/Helpers/NewHorizonsMusterTest.cpp
		nullkiller2/NewHorizonsAdventureSpellUnlockAITest.cpp
		nullkiller2/NewHorizonsArcaneReservoirAITest.cpp
		nullkiller2/NewHorizonsPeacemakerDangerAITest.cpp
		nullkiller2/NewHorizonsEstatesIncomeAITest.cpp
		nullkiller2/CoreStewardshipAITest.cpp
		nullkiller2/FourOfferProgressionAITest.cpp
		nullkiller2/NewHorizonsMarketSelectionAITest.cpp
		nullkiller2/Engine/ResourceTraderTest.cpp
		nullkiller2/NewHorizonsLearningMentorAITest.cpp
		nullkiller2/NewHorizonsLearningMasterTeacherAITest.cpp
		nullkiller2/NewHorizonsTeachingMeetingAITest.cpp
		nullkiller2/NewHorizonsScholarValueAITest.cpp
		nullkiller2/NewHorizonsExternalMusterAITest.cpp
		nullkiller2/NewHorizonsTownMusterAITest.cpp
		nullkiller2/NewHorizonsNeutralDiplomacyPlannerTest.cpp
		nullkiller2/Helpers/TinyH3MDimensionDoorExplorationTest.cpp
		nullkiller2/Pathfinding/AIPathNodePoolTest.cpp
		nullkiller2/Pathfinding/ArmyLossTest.cpp
		nullkiller2/Pathfinding/ChainReconstructionTest.cpp
		nullkiller2/Pathfinding/MarchLeftChainTest.cpp
		nullkiller2/Pathfinding/DimensionDoorActionTest.cpp
		nullkiller2/Pathfinding/CastleGateActionTest.cpp
		nullkiller2/Pathfinding/AdventureSpellDailyPathfindingTest.cpp
		nullkiller2/Pathfinding/NearestTownPortalAccessTest.cpp
	)

	list(APPEND test_HEADERS
		nullkiller2/Nulkiller2TestUtils.h
		nullkiller2/NullkillerTest.h
	)
	# This fixture follows adventure preparation into the combat AI consumer.
	list(APPEND test_SRCS nullkiller2/NewHorizonsElementalDwellingPriorityTest.cpp)
	if(ENABLE_BATTLE_AI)
		list(APPEND test_SRCS nullkiller2/NewHorizonsDemonicReserveAITest.cpp)
	endif()
endif()

if(ENABLE_NH_PERF_EXPERIMENTS)
	list(APPEND test_SRCS
		network/InitializationProfileTest.cpp
		network/InternalConnectionBenchmark.cpp
		network/ExperimentalSetFormationTest.cpp
	)
endif()

# This switch only registers tests; it never installs or activates spell content.
# Missing profile/sentinel is a test failure, not an accepted skip.
if(ENABLE_NEW_HORIZONS_MANAGED_TESTS)
	list(APPEND test_SRCS
		server/battles/NewHorizonsManagedMissileTest.cpp
		battleAI/NewHorizonsManagedMissileAITest.cpp
		server/battles/NewHorizonsAuthoredMagicMapTest.cpp
	)
endif()

assign_source_group(${test_SRCS} ${test_HEADERS})

set(mock_HEADERS
		mock/mock_battle_IBattleState.h
		mock/mock_battle_Unit.h
		mock/mock_Creature.h
		mock/mock_CreatureService.h
		mock/mock_IBattleInfoCallback.h
		mock/mock_scripting_Pool.h
		mock/mock_spells_Mechanics.h
		mock/mock_spells_Problem.h
		mock/mock_spells_Spell.h
		mock/mock_UnitEnvironment.h
		mock/mock_UnitInfo.h
		mock/mock_vstd_RNG.h
		mock/mock_CPSICallback.h
)

if(MSVC)
	set(gtest_force_shared_crt ON CACHE BOOL "Use shared (DLL) run-time lib even when Google Test is built as static lib." FORCE)
endif()
check_cxx_compiler_flag(-Wcharacter-conversion CHARCONV)
if(CHARCONV)
	add_compile_options(-Wno-error=character-conversion) #Used in googletest
endif()
check_cxx_compiler_flag(-Wimplicit-int-float-conversion CONV)
if(CONV)
	add_compile_options(-Wno-error=implicit-int-float-conversion) #Used in googletest
endif()
check_cxx_compiler_flag(-Wdeprecated-copy-with-user-provided-copy COPY)
if(COPY)
	add_compile_options(-Wno-deprecated-copy-with-user-provided-copy) #Used in googletest
endif()
check_cxx_compiler_flag(-Wvirtual-move-assign MOVE_ASSIGN)
if(MOVE_ASSIGN)
	add_compile_options(-Wno-error=virtual-move-assign) #GCC is too strict here
endif()
add_subdirectory_with_folder("3rdparty" "${googleTest_Dir}" "${CMAKE_CURRENT_BINARY_DIR}/googletest" EXCLUDE_FROM_ALL)

# Pure profiling controls do not initialize a world or require original assets.
if(ENABLE_NH_PERF_EXPERIMENTS)
	add_executable(nhInitializationProfileTest network/InitializationProfileTest.cpp)
	target_include_directories(nhInitializationProfileTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
	target_link_libraries(nhInitializationProfileTest PRIVATE gtest_main gmock vcmi ${SYSTEM_LIBS})
	add_test(NAME nhInitializationProfileTest COMMAND nhInitializationProfileTest)
	set_tests_properties(nhInitializationProfileTest PROPERTIES TIMEOUT 10 LABELS "performance;component")
endif()

add_executable(vcmitest ${test_SRCS} ${test_HEADERS} ${mock_HEADERS})
target_sources(vcmitest PRIVATE ../AI/HorizonsAI/AdventurePlannerTest.cpp
	../AI/HorizonsAI/GovernanceTest.cpp ../AI/HorizonsAI/HorizonsAITest.cpp
	battleAI/HorizonsBattleAITest.cpp battleAI/HorizonsBattleAIRejectionTest.cpp
	bonus/TownStructureBonusIdentifierTest.cpp)
nh_enable_test_unity_build(vcmitest)

add_executable(nhIndependentPlannerTest EXCLUDE_FROM_ALL
	main.cpp CVcmiTestConfig.cpp
	mock/mock_MapService.cpp mock/mock_MapServiceTinyH3M.cpp
	mock/TinyMapGameTest.cpp mock/TinyH3MWriter.cpp mock/TinyH3MBuilder.cpp
	mock/GameHandlerTestServer.cpp server/battles/BattleTestFixture.cpp
	../AI/HorizonsAI/AdventurePlannerTest.cpp ../AI/HorizonsAI/GovernanceTest.cpp
	../AI/HorizonsAI/HorizonsAITest.cpp battleAI/HorizonsBattleAITest.cpp
	battleAI/HorizonsBattleAIRejectionTest.cpp bonus/TownStructureBonusIdentifierTest.cpp)
target_include_directories(nhIndependentPlannerTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(nhIndependentPlannerTest PRIVATE gtest gmock vcmi vcmiservercommon TBB::tbb Threads::Threads ${SYSTEM_LIBS})
vcmi_set_output_dir(nhIndependentPlannerTest "")

add_executable(nhReportedGameplayTest EXCLUDE_FROM_ALL
	main.cpp CVcmiTestConfig.cpp
	mock/mock_MapService.cpp mock/mock_MapServiceTinyH3M.cpp
	mock/TinyMapGameTest.cpp mock/TinyH3MWriter.cpp mock/TinyH3MBuilder.cpp
	mock/GameHandlerTestServer.cpp server/battles/BattleTestFixture.cpp
	server/queries/MovementQueryReadinessTest.cpp
	server/battles/WitchHutVisitTest.cpp
	server/battles/NewHorizonsMysticismRecoveryTest.cpp
	server/battles/NewHorizonsHasteSpecialtyTest.cpp
	server/battles/NewHorizonsSpecialtyArtAgreementTest.cpp
	server/GovernorJurisdictionTest.cpp
	map/StrongholdStartingDevelopmentTest.cpp battle/BattleResultReplyTest.cpp)
target_include_directories(nhReportedGameplayTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}")
target_link_libraries(nhReportedGameplayTest PRIVATE gtest gmock vcmi vcmiservercommon TBB::tbb Threads::Threads ${SYSTEM_LIBS})
vcmi_set_output_dir(nhReportedGameplayTest "")

add_executable(nhCaravanTest
	main.cpp
	CVcmiTestConfig.cpp
	mock/mock_MapService.cpp
	mock/mock_MapServiceTinyH3M.cpp
	mock/TinyMapGameTest.cpp
	mock/TinyH3MWriter.cpp
	mock/TinyH3MBuilder.cpp
	mock/GameHandlerTestServer.cpp
	game/CaravanTest.cpp
	game/GovernorCaravanProjectsTest.cpp
	game/CaravanArmyTest.cpp
	game/CaravansMatchOptionTest.cpp
	network/CaravanPublicationTest.cpp
	pathfinder/CaravanRoutingTest.cpp
	serializer/CaravanStateTest.cpp
)
target_include_directories(nhCaravanTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}")
target_link_libraries(nhCaravanTest PRIVATE gtest gmock vcmi vcmiservercommon TBB::tbb Threads::Threads ${SYSTEM_LIBS})
vcmi_set_output_dir(nhCaravanTest "")
enable_pch(nhCaravanTest)
add_test(NAME nhCaravanTest COMMAND nhCaravanTest)
set_tests_properties(nhCaravanTest PROPERTIES
	WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/bin/" TIMEOUT 180 LABELS "adventure;caravan")

# Let local feature validation run without compiling the full native suite.
add_executable(nhGovernorResearchTest EXCLUDE_FROM_ALL
	main.cpp
	CVcmiTestConfig.cpp
	mock/mock_MapService.cpp
	mock/mock_MapServiceTinyH3M.cpp
	mock/TinyMapGameTest.cpp
	mock/TinyH3MWriter.cpp
	mock/TinyH3MBuilder.cpp
	mock/GameHandlerTestServer.cpp
	game/NewHorizonsRecruitmentGrowthTest.cpp
	hero/NewHorizonsStartingEquipmentProjectionTest.cpp
	server/CoreStewardshipTest.cpp
	server/GovernorOnlyStewardsTest.cpp
	server/EstatesTransactionsTest.cpp
	server/NewHorizonsStartingEquipmentTest.cpp
	server/GovernorJurisdictionTest.cpp
	server/GovernorProjectFixtureExportTest.cpp
	server/GovernorProjectTest.cpp
	server/GovernorHallEconomyTest.cpp
	server/GovernorTerrainEconomyTest.cpp
	server/GovernorTerrainProvisioningTest.cpp
	server/GovernorProjectExpansionTest.cpp
	server/GovernorFactionProgramTest.cpp
	server/GovernorLandUseTest.cpp
	server/GovernorFactionProjectsTest.cpp
	server/GovernorMineGuardsTest.cpp
	server/GovernorAppointmentTest.cpp
	server/GovernorsMatchOptionTest.cpp
	server/TownDevelopmentTest.cpp
	server/TownNameSpecializationsTest.cpp
	server/battles/BattleTestFixture.cpp
	server/battles/GovernorFortificationTest.cpp
	server/GovernorResearchTest.cpp
	server/GovernorResearchFixtureExportTest.cpp
	server/NewHorizonsPortalSummoningTest.cpp
)
target_include_directories(nhGovernorResearchTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(nhGovernorResearchTest PRIVATE gtest gmock vcmi vcmiservercommon TBB::tbb Threads::Threads ${SYSTEM_LIBS})

# The GUI-to-autofight owner is tested separately from the client application.
# Link the shared facade, never a second copy of core or AI globals.
add_executable(nhInitialAutofightTaskTest
	main.cpp
	CVcmiTestConfig.cpp
	mock/mock_MapService.cpp
	mock/mock_MapServiceTinyH3M.cpp
	mock/TinyMapGameTest.cpp
	mock/TinyH3MWriter.cpp
	mock/TinyH3MBuilder.cpp
	mock/GameHandlerTestServer.cpp
	server/battles/BattleTestFixture.cpp
	../client/InitialAutofightTask.cpp
	client/InitialAutofightTaskTest.cpp
	client/ClientGameplayRetirementTest.cpp
)
target_include_directories(nhInitialAutofightTaskTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}")
target_compile_features(nhInitialAutofightTaskTest PRIVATE cxx_std_20)
target_link_libraries(nhInitialAutofightTaskTest PRIVATE gtest gmock vcmi vcmiservercommon TBB::tbb Threads::Threads ${SYSTEM_LIBS})
add_test(NAME nhInitialAutofightTaskTest COMMAND nhInitialAutofightTaskTest)
set_tests_properties(nhInitialAutofightTaskTest PROPERTIES TIMEOUT 180 LABELS "battle;client;ownership")
add_executable(nhBattleActivationInputDispatchTest ../client/tests/BattleActivationInputDispatchTest.cpp)
add_test(NAME nhBattleActivationInputDispatchTest COMMAND nhBattleActivationInputDispatchTest)
add_executable(nhBattleEndDispatchTest ../client/tests/BattleEndDispatchTest.cpp)
add_test(NAME nhBattleEndDispatchTest COMMAND nhBattleEndDispatchTest)
add_executable(nhBattleCallbackRegistryTest ../client/tests/BattleCallbackRegistryTest.cpp)
add_test(NAME nhBattleCallbackRegistryTest COMMAND nhBattleCallbackRegistryTest)
add_executable(nhProjectileFlightLifecycleTest ../client/tests/ProjectileFlightLifecycleTest.cpp)
add_test(NAME nhProjectileFlightLifecycleTest COMMAND nhProjectileFlightLifecycleTest)
add_executable(nhWindowSceneRedrawTest ../client/tests/WindowSceneRedrawTest.cpp)
add_test(NAME nhWindowSceneRedrawTest COMMAND nhWindowSceneRedrawTest)
add_executable(nhMapTransitionSnapshotTest ../client/tests/MapTransitionSnapshotTest.cpp)
target_link_libraries(nhMapTransitionSnapshotTest PRIVATE Threads::Threads)
add_test(NAME nhMapTransitionSnapshotTest COMMAND nhMapTransitionSnapshotTest)

add_executable(nhHeroPositiveProcPresentationTest ../client/tests/HeroPositiveProcPresentationTest.cpp)
add_test(NAME nhHeroPositiveProcPresentationTest COMMAND nhHeroPositiveProcPresentationTest)
add_executable(nhAnimationPhaseStartTest ../client/tests/AnimationPhaseStartTest.cpp)
add_test(NAME nhAnimationPhaseStartTest COMMAND nhAnimationPhaseStartTest)
add_executable(nhTideOrbTimelineTest ../client/tests/TideOrbTimelineTest.cpp)
target_compile_features(nhTideOrbTimelineTest PRIVATE cxx_std_20)
add_test(NAME nhTideOrbTimelineTest COMMAND nhTideOrbTimelineTest)

add_executable(nhSupportTentArtTest ../client/tests/SupportTentArtTest.cpp ../client/render/SupportTentArt.cpp
	../client/render/SupportTentFrameLayers.cpp ../client/render/SupportTentIconArt.cpp)
target_include_directories(nhSupportTentArtTest PRIVATE "${CMAKE_SOURCE_DIR}/client")
target_compile_features(nhSupportTentArtTest PRIVATE cxx_std_20)
target_link_libraries(nhSupportTentArtTest PRIVATE vcmi)
add_test(NAME nhSupportTentArtTest COMMAND nhSupportTentArtTest "${CMAKE_SOURCE_DIR}/config/newHorizonsSupportTents.json")

# Asset-free state checks only; native authority tests retain their TEST profile.
set_tests_properties(
	nhHeroDevelopmentNavigationTest nhHeroMasteryDialogStateTest
	nhExchangeSecondarySkillSlotsTest nhStackInfoPanelHoverStateTest nhFrozenApplicationFeedbackTest
	nhBattleStackColorPresentationTest
	nhProjectileFlightLifecycleTest nhWindowSceneRedrawTest nhMapTransitionSnapshotTest
	nhBattleEndDispatchTest nhBattleCallbackRegistryTest nhBattleActivationInputDispatchTest
	nhHeroPositiveProcPresentationTest nhAnimationPhaseStartTest nhTideOrbTimelineTest
	PROPERTIES LABELS "nh-pure;ui;state" TIMEOUT 10)
# Image-sized pixel work: Debug builds (the Windows CI) need more than the 10 s pure-state budget.
set_tests_properties(nhSupportTentArtTest PROPERTIES LABELS "nh-pure;ui;state" TIMEOUT 30)
add_executable(nhReleaseUpdatePolicyTest
	../client/tests/ReleaseUpdatePolicyTest.cpp
	../client/mainmenu/ReleaseUpdatePolicy.cpp)
target_link_libraries(nhReleaseUpdatePolicyTest PRIVATE vcmi)
set_target_properties(nhReleaseUpdatePolicyTest PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME nhReleaseUpdatePolicyTest COMMAND nhReleaseUpdatePolicyTest)
add_executable(nhReleaseUpdateTransportProbe
	../client/tests/ReleaseUpdateTransportProbe.cpp
	../client/mainmenu/ReleaseUpdateTransport.cpp)
if(WIN32)
	target_link_libraries(nhReleaseUpdateTransportProbe PRIVATE winhttp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	find_package(CURL REQUIRED)
	target_link_libraries(nhReleaseUpdateTransportProbe PRIVATE CURL::libcurl)
endif()
# The default test is offline. A maintainer may explicitly opt in with --live.
add_test(NAME nhReleaseUpdateTransportCancelled COMMAND nhReleaseUpdateTransportProbe)
if(ENABLE_NULLKILLER2_AI)
	# Nullkiller tests use internal AI symbols, so embed AI objects in vcmitest
	# instead of linking the facade and loading a second copy of lib globals.
	if(WIN32)
		# This executable owns the embedded definitions rather than importing a DLL.
		target_compile_definitions(vcmitest PRIVATE VCMI_DLL_STATIC=1)
	endif()
	target_sources(vcmitest PRIVATE $<TARGET_OBJECTS:Nullkiller2>)
	set(vcmitest_LIBS gtest gmock vcmiMain vcmiservercommon TBB::tbb ${SYSTEM_LIBS})
	foreach(optional_vcmitest_target IN ITEMS EmptyAI HorizonsAI HorizonsBattleAI StupidAI)
		if(TARGET ${optional_vcmitest_target})
			list(APPEND vcmitest_LIBS ${optional_vcmitest_target})
		endif()
	endforeach()

	# Exercise internal Nullkiller goals through the normal command entry point.
	# As in vcmitest, the executable owns the AI objects and a single core.
	add_executable(nhCaravanAITest
		main.cpp
		CVcmiTestConfig.cpp
		mock/mock_MapService.cpp
		mock/mock_MapServiceTinyH3M.cpp
		mock/TinyMapGameTest.cpp
		mock/TinyH3MWriter.cpp
		mock/TinyH3MBuilder.cpp
		mock/GameHandlerTestServer.cpp
		nullkiller2/CaravanReinforcementTest.cpp
		nullkiller2/GovernorAdministrationAITest.cpp
		$<TARGET_OBJECTS:Nullkiller2>
	)
	target_include_directories(nhCaravanAITest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}")
	target_link_libraries(nhCaravanAITest PRIVATE ${vcmitest_LIBS} Threads::Threads)
	if(TARGET BattleAI)
		target_sources(nhCaravanAITest PRIVATE server/battles/BattleTestFixture.cpp battleAI/HypotheticWallTest.cpp $<TARGET_OBJECTS:BattleAI>)
	endif()
	if(WIN32)
		target_compile_definitions(nhCaravanAITest PRIVATE VCMI_DLL_STATIC=1)
	endif()
	vcmi_set_output_dir(nhCaravanAITest "")
	enable_pch(nhCaravanAITest)
	add_test(NAME nhCaravanAITest COMMAND nhCaravanAITest)
	set_tests_properties(nhCaravanAITest PROPERTIES
		WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/bin/" TIMEOUT 180 LABELS "adventure;caravan;ai")
else()
	set(vcmitest_LIBS gtest gmock vcmi vcmiservercommon ${SYSTEM_LIBS})
endif()
target_link_libraries(vcmitest PRIVATE ${vcmitest_LIBS})

# Pure generated-source migration, with an explicit resource catalogue and no
# game bootstrap. Execution/continuation cases remain in MapScriptTest.
add_executable(nhNativeMapImportTest map/NativeMapImportTest.cpp)
target_link_libraries(nhNativeMapImportTest PRIVATE gtest_main vcmi ${SYSTEM_LIBS})
add_test(NAME nhNativeMapImportTest COMMAND nhNativeMapImportTest)
set_tests_properties(nhNativeMapImportTest PROPERTIES TIMEOUT 60 LABELS "native-rules;map;component")

add_executable(nhNativeCombatEventDispatchTest scripting/NativeCombatEventDispatchTest.cpp)
target_link_libraries(nhNativeCombatEventDispatchTest PRIVATE gtest_main vcmi ${SYSTEM_LIBS})
add_test(NAME nhNativeCombatEventDispatchTest COMMAND nhNativeCombatEventDispatchTest)
set_tests_properties(nhNativeCombatEventDispatchTest PROPERTIES TIMEOUT 60 LABELS "native-rules;battle;component")

add_executable(nhNativeRuleRegistrationTest scripting/NativeRuleRegistrationTest.cpp)
target_link_libraries(nhNativeRuleRegistrationTest PRIVATE gtest_main vcmi ${SYSTEM_LIBS})
add_test(NAME nhNativeRuleRegistrationTest COMMAND nhNativeRuleRegistrationTest)
set_tests_properties(nhNativeRuleRegistrationTest PROPERTIES TIMEOUT 60 LABELS "native-rules;component"
	ENVIRONMENT "NH_RULE_SOURCE_ROOT=${CMAKE_SOURCE_DIR}")

target_include_directories(vcmitest
		PUBLIC	${CMAKE_CURRENT_SOURCE_DIR}
		PRIVATE	${GTestSrc}
		PRIVATE	${GTestSrc}/include
		PRIVATE	${GMockSrc}
		PRIVATE	${GMockSrc}/include
)

# Running tests one by one using ctest not recommended due to vcmi having
# slow global initialization.
gtest_discover_tests(vcmitest
	WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/bin/")

vcmi_set_output_dir(vcmitest "")

enable_pch(vcmitest)

file (GLOB_RECURSE testdata "testdata/*.*")
foreach(resource ${testdata})
	get_filename_component(filename ${resource} NAME)
	get_filename_component(dir ${resource} DIRECTORY)
	get_filename_component(dirname ${dir} NAME)
	set (output "")
	while(NOT ${dirname} STREQUAL testdata)
		get_filename_component(path_component ${dir} NAME)
		set (output "${path_component}/${output}")
		get_filename_component(dir ${dir} DIRECTORY)
		get_filename_component(dirname ${dir} NAME)
	endwhile()
	set(output "${CMAKE_BINARY_DIR}/bin/test/testdata/${output}/${filename}")
	configure_file(${resource} ${output} COPYONLY)
endforeach()

option(ENABLE_NH_BUG_REPORT_REGRESSION "Build bug report privacy regressions" ON)
if(ENABLE_NH_BUG_REPORT_REGRESSION)
	if(TARGET nhCrashReportCaptureTest)
		add_test(NAME nhCrashReportCaptureTest COMMAND nhCrashReportCaptureTest)
		set_tests_properties(nhCrashReportCaptureTest PROPERTIES TIMEOUT 30 LABELS "privacy;process")
	endif()
	add_executable(nhBugReportDraftTest
		../client/tests/BugReportDraftTest.cpp
		../client/bugreport/BugReportDraft.cpp)
	target_link_libraries(nhBugReportDraftTest PRIVATE vcmi)
	set_target_properties(nhBugReportDraftTest PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
	add_test(NAME nhBugReportDraftTest COMMAND nhBugReportDraftTest)
	add_executable(nhBugReportDataTest
		../client/tests/BugReportDataTest.cpp
		../client/bugreport/BugReportData.cpp)
	target_link_libraries(nhBugReportDataTest PRIVATE vcmi)
	set_target_properties(nhBugReportDataTest PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
	add_test(NAME nhBugReportDataTest COMMAND nhBugReportDataTest)
	set_tests_properties(nhBugReportDraftTest nhBugReportDataTest PROPERTIES
		LABELS "nh-pure;ui;privacy" TIMEOUT 10)
endif()

include(StartingPerkTests.cmake)
include(ReplayDayZeroTests.cmake)
include(SethRoyalTests.cmake)
include(CreatureProtectionTests.cmake)
include(NativeAcceptanceBenchmarks.cmake)
