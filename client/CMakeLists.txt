set(vcmiclientcommon_SRCS
	CPlayerInterfaceProgressionDialogs.cpp
	HeroProgressionNetPacks.cpp
	widgets/CommandArmySlotPresentation.cpp
	widgets/LeadershipEfficiencyPresentation.cpp
	battle/BattleLeadershipPresentation.cpp
	windows/CommandPresentation.cpp
	windows/CommandEnhancementWindow.cpp
	StdInc.cpp

	adventureMap/AdventureMapInterface.cpp
	adventureMap/AdventureMapShortcuts.cpp
	adventureMap/StewardReminder.cpp
	adventureMap/AdventureMapWidget.cpp
	adventureMap/AdventureMapButtons.cpp
	adventureMap/AdventureOptions.cpp
	adventureMap/CInGameConsole.cpp
	adventureMap/CInfoBar.cpp
	adventureMap/CList.cpp
	adventureMap/CMinimap.cpp
	adventureMap/CResDataBar.cpp
	adventureMap/MapAudioPlayer.cpp
	adventureMap/TurnTimerWidget.cpp

	battle/BattleSoulChainTargeting.cpp
	battle/BattleStackAttacks.cpp
	battle/BattleStackProjectiles.cpp
	battle/BattleActionsController.cpp
	battle/BattleActionCursor.cpp
	battle/BattlePointBlankPresentation.cpp
	battle/BattleDemonicGateUI.cpp
	battle/BattleMagicArrowUI.cpp
	battle/TentRiderPresentation.cpp
	battle/LifeDrainPresentation.cpp
	battle/BattleSpellManaPreview.cpp
	battle/BattleMovementPreview.cpp
	battle/BattleAnimationClasses.cpp
	battle/BattleConsole.cpp
	battle/BattleEffectsController.cpp
	battle/ForceLancePresentation.cpp
	battle/ForceLancePresentation.h
	battle/BattleFieldController.cpp
	battle/BattleHero.cpp
	battle/BattleHeroActionWindow.cpp
	battle/BattleHeroStatus.cpp
	battle/BattleSpellPresentation.cpp
	battle/OverflowSpellPresentation.cpp
	battle/LivingArmorSpawnPresentation.cpp
	battle/BattleFocusMagicProjectile.cpp
	battle/BattleRangedAnimation.cpp
	battle/BattleRangedChainPresentation.cpp
	battle/ThunarRangedPresentation.cpp
	battle/StormHeraldRangedPresentation.cpp
	battle/BattleHeroActionAvailability.cpp
	battle/MagicArrowOverchargeWindow.cpp
	battle/PurifyWindow.cpp
	battle/ConsecratedArmsPrayerFlow.cpp
	battle/ConsecratedArmsPrayerTargeting.cpp
	battle/BattleHeroOrderTargeting.cpp
	battle/DoubleCastCue.cpp
	battle/ShadowGiftWindow.cpp
	battle/SelectiveDispelWindow.cpp
	battle/TemporalFieldWindow.cpp
	battle/FocusFireTargetWindow.cpp
	battle/BattleOrderPresentation.cpp
	battle/BattleOrderHelp.cpp
	battle/BattleInterface.cpp
	battle/BattleActivationPresentation.cpp
	battle/CreatureContinuationUI.cpp
	battle/BattleObstacleController.cpp
	battle/BattleOverlayLogVisualizer.cpp
	battle/BattleProjectileController.cpp
	battle/BattleProjectileResources.cpp
	battle/BattleRenderer.cpp
	battle/BattleResultWindow.cpp
	battle/BattleSiegeController.cpp
	battle/AerialSupremacyPresentation.cpp
	battle/BattleStacksController.cpp
	battle/BattleStackAmountPresentation.cpp
	battle/StackInfoVitalStatus.cpp
	battle/BattleTargetSelectionPanel.cpp
	battle/BattleWindow.cpp
	battle/SylvanAmbushWaitButton.cpp
	battle/PassiveFactionSkillPresentation.cpp
	battle/CreatureAnimation.cpp
	battle/HeroInfoWindow.cpp
	battle/QuickSpellPanel.cpp
	battle/FrozenStatusPresentation.cpp
	battle/StackInfoBasicPanel.cpp
	battle/StackTemporaryStatusPresenter.cpp
	battle/StackInfoActionStatus.cpp
	battle/StackSpellStatusPresentation.cpp
	battle/StackQueue.cpp
	battle/UnitActionPanel.cpp

	gui/CIntObject.cpp
	gui/CursorHandler.cpp
	gui/CursorHandlerReach.cpp
	gui/EventDispatcher.cpp
	gui/EventsReceiver.cpp
	gui/InterfaceObjectConfigurable.cpp
	gui/FramerateManager.cpp
	gui/ShortcutHandler.cpp
	gui/WindowHandler.cpp

	lobby/BattleOnlyModeTab.cpp
	lobby/CBonusSelection.cpp
	lobby/CCampaignInfoScreen.cpp
	lobby/CLobbyScreen.cpp
	lobby/CSavingScreen.cpp
	lobby/CScenarioInfoScreen.cpp
	lobby/CSelectionBase.cpp
	lobby/TurnOptionsTab.cpp
	lobby/ExtraOptionsTab.cpp
	lobby/OptionsTab.cpp
	lobby/OptionsTabTooltip.cpp
	lobby/OptionsTabBase.cpp
	lobby/RandomMapTab.cpp
	lobby/RandomMapTabTemplates.cpp
	lobby/SelectionTab.cpp

	mainmenu/CCampaignScreen.cpp
	mainmenu/CMainMenu.cpp
	mainmenu/ReleaseUpdatePolicy.cpp
	mainmenu/ReleaseUpdateTransport.cpp
	mainmenu/ReleaseUpdateController.cpp
	mainmenu/CPrologEpilogVideo.cpp
	mainmenu/CreditsScreen.cpp
	mainmenu/CHighScoreScreen.cpp
	mainmenu/CStatisticScreen.cpp

	mapView/MapRenderer.cpp
	mapView/MapRendererContext.cpp
	mapView/MapRendererContextState.cpp
	mapView/MapView.cpp
	mapView/MapViewActions.cpp
	mapView/MapViewCache.cpp
	mapView/MapViewController.cpp
	mapView/MapViewTransitionSnapshot.cpp
	mapView/MapViewModel.cpp
	mapView/mapHandler.cpp
	mapView/MapOverlayLogVisualizer.cpp

	netlag/NetworkLagCompensator.cpp
	netlag/NetworkLagPreparedReplay.cpp
	netlag/NetworkLagPreparedRetirement.cpp
	netlag/NetworkLagReplyState.cpp
	netlag/NetworkLagRollbackCopy.cpp
	netlag/PreparedNetworkLagRetirement.cpp
	netlag/PackRollbackGeneratorVisitor.cpp

	replay/GameplayReplayer.cpp
	replay/ReplayPlanner.cpp
	replay/ClientPacketReceiveSession.cpp
	replay/ClientOwnedRecipientCapture.cpp
	replay/ClientReceiveAccess.cpp
	replay/ClientReceiveConsumedFactory.cpp
	replay/PreparedClientBattleReplay.cpp
	replay/PreparedClientReplayFactory.cpp
	replay/PreparedClientWorldReplay.cpp
	replay/PreparedConsumedBattleReply.cpp
	replay/ReplayAbortOverlay.cpp
	replay/ReplaySelectionWindow.cpp

	render/AssetGenerator.cpp
	render/AssetGeneratorCreaturePanel.cpp
	render/AssetGeneratorSupportTents.cpp
	render/SupportTentArt.cpp
	render/SupportTentFrameLayers.cpp
	render/AssetGeneratorSupportTentIcons.cpp
	render/SupportTentIconArt.cpp
	render/PointBlankCursor.cpp
	render/ReachCursorBody.cpp
	render/ReachCursorCache.cpp
	render/ReachCursorHandoff.cpp
	render/ReachCursorImage.cpp
	render/ReachCursorLayout.cpp
	render/CAnimation.cpp
	render/CDefFile.cpp
	render/ColorFilter.cpp
	render/Colors.cpp
	render/Graphics.cpp
	render/IFont.cpp
	render/ImageLocator.cpp
	render/hdEdition/HdImageLoader.cpp
	render/hdEdition/PakLoader.cpp
	render/hdEdition/DdsFormat.cpp

	globalLobby/GlobalLobbyAddChannelWindow.cpp
	globalLobby/GlobalLobbyClient.cpp
	globalLobby/GlobalLobbyInviteWindow.cpp
	globalLobby/GlobalLobbyLoginWindow.cpp
	globalLobby/GlobalLobbyRoomWindow.cpp
	globalLobby/GlobalLobbyServerSetup.cpp
	globalLobby/GlobalLobbyWidget.cpp
	globalLobby/GlobalLobbyWindow.cpp

	widgets/Buttons.cpp
	widgets/CComponent.cpp
	widgets/CComponentHolder.cpp
	widgets/CExchangeController.cpp
	widgets/CGarrisonInt.cpp
	widgets/CreatureCostBox.cpp
	widgets/ComboBox.cpp
	widgets/ControllerActionButton.cpp
	widgets/CTextInput.cpp
	widgets/GraphicalPrimitiveCanvas.cpp
	widgets/Images.cpp
	widgets/MiscWidgets.cpp
	widgets/BattleMoraleLuckBox.cpp
	widgets/CreaturePic.cpp
	widgets/CreaturePreviewAnimation.cpp
	widgets/CViewport.cpp
	widgets/ObjectLists.cpp
	widgets/TextControls.cpp
	widgets/Scrollable.cpp
	widgets/Slider.cpp
	widgets/CArtifactsOfHeroBase.cpp
	widgets/SupportEquipmentPresentation.cpp
	widgets/CartStoresPresentation.cpp
	widgets/CArtifactsOfHeroMain.cpp
	widgets/CArtifactsOfHeroKingdom.cpp
	widgets/CArtifactsOfHeroAltar.cpp
	widgets/CArtifactsOfHeroMarket.cpp
	widgets/CArtifactsOfHeroBackpack.cpp
	widgets/RadialMenu.cpp
	widgets/VideoWidget.cpp
	widgets/markets/CAltarArtifacts.cpp
	widgets/markets/CAltarCreatures.cpp
	widgets/markets/CArtifactsBuying.cpp
	widgets/markets/CArtifactsSelling.cpp
	widgets/markets/CFreelancerGuild.cpp
	widgets/markets/CMarketResources.cpp
	widgets/markets/CTransferResources.cpp
	widgets/markets/CMarketBase.cpp
	widgets/markets/TradePanels.cpp

	windows/CCastleInterface.cpp
	windows/FortRecruitArea.cpp
	windows/FortRecruitmentPresentation.cpp
	windows/TownGrowthPresentation.cpp
	windows/TownStructureStateFrames.cpp
	windows/CCreatureWindow.cpp
	windows/StackAbilityCards.cpp
	windows/CreatureUpgradeConfirmation.cpp
	windows/CStackExperienceDetailsWindow.cpp
	windows/CExchangeWindow.cpp
	windows/CHeroOverview.cpp
	windows/HeroStartingPreview.cpp
	windows/CHeroWindow.cpp
	windows/CHeroWindowLayout.cpp
	windows/HeroCapabilityText.cpp
	windows/HeroClassLeanIndicator.cpp
	windows/HeroExperienceBar.cpp
	windows/HeroWindowCommandReadout.cpp
	windows/HeroWindowStatRow.cpp
	windows/SpellSchoolBadge.cpp
	windows/CHeroDemonicReserve.cpp
	windows/HeroGrowthWindow.cpp
	windows/HeroSkillOddsWindow.cpp
	windows/HeroTemporaryEffectsWindow.cpp
	windows/NewHorizonsPerkBrowser.cpp
	windows/HeroMasteryWindow.cpp
	windows/CKingdomInterface.cpp
	windows/CMapOverview.cpp
	windows/CMarketWindow.cpp
	windows/CMessage.cpp
	windows/CPuzzleWindow.cpp
	windows/CJournalWindow.cpp
	windows/CQuestLog.cpp
	windows/CScenarioEventJournal.cpp
	windows/SpellbookEntryPresentation.cpp
	windows/CSpellWindow.cpp
	windows/CSpellWindowBookmarks.cpp
	windows/CSpellWindowSpellArea.cpp
	windows/SpellbookPrayers.cpp
	windows/CSpellWindowHelp.cpp
	windows/SpellbookReadout.cpp
	windows/CTutorialWindow.cpp
	windows/wiki/WikiCommon.cpp
	windows/wiki/WikiWindow.cpp
	windows/wiki/WikiMarkdown.cpp
	windows/wiki/markdown/MDParser.cpp
	windows/wiki/markdown/MDRenderer.cpp
	windows/wiki/markdown/MDWidgets.cpp
	windows/wiki/WikiCreatureContent.cpp
	windows/wiki/WikiHeroContent.cpp
	windows/wiki/WikiArtifactContent.cpp
	windows/wiki/WikiModContent.cpp
	windows/wiki/WikiTownContent.cpp
	bugreport/BugReportData.cpp
	bugreport/BugReportDraft.cpp
	windows/BugReportWindow.cpp
	windows/BugReportNoticeWindow.cpp
	windows/BugReportLogWindow.cpp
	windows/BugReportTextInput.cpp
	windows/CWindowObject.cpp
	windows/CreaturePurchaseCard.cpp
	windows/NewHorizonsCreatureAbilityHelp.cpp
	windows/CreatureBonusStatusPresentation.cpp
	windows/CreatureOrderStatusPresentation.cpp
	windows/GUIClasses.cpp
	windows/CRecruitmentWindow.cpp
	windows/CLevelWindow.cpp
	windows/CFourOfferLevelWindow.cpp
	windows/CFourOfferLevelChoices.cpp
	windows/CFourOfferLevelActions.cpp
	windows/CLevelWindowChoices.cpp
	windows/LevelUpChoiceCards.cpp
	windows/CreatureLeadershipPresentation.cpp
	windows/CreatureStatPresentation.cpp
	windows/CreatureActiveEffectsSection.cpp
	windows/CreatureSupplementalStats.cpp
	windows/CLevelWindowReroll.cpp
	windows/NewHorizonsMusterUI.cpp
	windows/InfoWindows.cpp
	windows/InfoWindowDetails.cpp
	windows/KingdomHeroHelp.cpp
	windows/CaravanTownButton.cpp
	windows/CaravanWindow.cpp
	windows/CaravanWindowPages.cpp
	windows/QuickRecruitmentWindow.cpp
	windows/QuickRecruitmentPricing.cpp
	windows/CHeroBackpackWindow.cpp
	windows/CWindowWithArtifacts.cpp
	windows/settings/GeneralOptionsTab.cpp
	windows/settings/OtherOptionsTab.cpp
	windows/settings/SettingsMainWindow.cpp
	windows/settings/BattleOptionsTab.cpp
	windows/settings/AdventureOptionsTab.cpp
	windows/settings/KeyBindingsWindow.cpp

	xBRZ/xbrz.cpp

	ArtifactsUIController.cpp
	GameEngine.cpp
	GameInstance.cpp
	Translator.cpp
	CPlayerInterface.cpp
	CPlayerInterfaceBattleActivation.cpp
	CPlayerInterfaceObjectRemoval.cpp
	CPlayerInterfaceAutofight.cpp
	ClientInitialAutofight.cpp
	ClientRequestSubmission.cpp
	InitialAutofightTask.cpp
	battle/BattleWindowAutofight.cpp
	CPlayerInterfaceLevelUp.cpp
	EstatesNetPacks.cpp
	widgets/GarrisonBulkTransfer.cpp
	widgets/MarchLeftIndicator.cpp
	widgets/MarchLeftWarning.cpp
	windows/CBlacksmithDialog.cpp
	windows/TownEstateUI.cpp
	windows/TownEstateUI.h
	CPlayerInterfaceFourOfferLevel.cpp
	CPlayerInterfaceLevelDialogs.cpp
	PlayerLocalState.cpp
	CServerHandler.cpp
	Client.cpp
	ClientBattleActionDispatch.cpp
	ClientPacketDispatch.cpp
	ClientPacketApply.cpp
	ClientGameplayTeardown.cpp
	ClientOwnedReceiveRetirement.cpp
	ClientBattleInterfaceDispatch.h
	replay/ClientOwnedBattleFrames.cpp
	PerfTrace.cpp
	ClientCommandManager.cpp
	GameChatHandler.cpp
	HeroMovementController.cpp
	NetPacksClient.cpp
	ClientGarrisonPackets.cpp
	NetPacksLobbyClient.cpp
	ServerRunner.cpp
	UIHelper.cpp
	NewHorizonsNecromancyText.cpp
	Discord.cpp
)

set(vcmiclientcommon_HEADERS
	StdInc.h
	BattleActivationInputDispatch.h
	BattleEndDispatch.h

	adventureMap/AdventureMapInterface.h
	adventureMap/AdventureMapShortcuts.h
	adventureMap/StewardReminder.h
	adventureMap/AdventureMapWidget.h
	adventureMap/AdventureState.h
	adventureMap/AdventureOptions.h
	adventureMap/CInGameConsole.h
	adventureMap/CInfoBar.h
	adventureMap/CList.h
	adventureMap/CMinimap.h
	adventureMap/CResDataBar.h
	adventureMap/MapAudioPlayer.h
	adventureMap/TurnTimerWidget.h

	battle/TentRiderPresentation.h
	battle/LifeDrainPresentation.h
	battle/BattleActionsController.h
	battle/BattlePointBlankPresentation.h
	battle/BattleMovementPreview.h
	battle/BattleAnimationClasses.h
	battle/BattleConsole.h
	battle/BattleEffectsController.h
	battle/BattleFieldController.h
	battle/BattleFieldReachability.h
	battle/BattleHero.h
	battle/HeroPositiveProcPresentation.h
	battle/BattleHeroActionWindow.h
	battle/ElementalAttunementPresentation.h
	battle/PoisonPresentation.h
	battle/ThunarRangedPresentation.h
	battle/StormHeraldRangedPresentation.h
	battle/MagicArrowOverchargeWindow.h
	battle/PurifyWindow.h
	battle/ConsecratedArmsPrayerChoice.h
	battle/ConsecratedArmsPrayerFlow.h
	battle/ConsecratedArmsPrayerTargeting.h
	battle/DoubleCastCue.h
	battle/SelectiveDispelWindow.h
	battle/TemporalFieldWindow.h
	battle/FocusFireTargetWindow.h
	battle/NewHorizonsBattleStatus.h
	battle/NewHorizonsQueueActivationStatus.h
	battle/NewHorizonsProtectLink.h
	battle/NewHorizonsHoldAnchor.h
	battle/StackInfoPanelHoverState.h
	battle/NewHorizonsOrderPresentation.h
	battle/StackSpellStatusPresentation.h
	windows/NewHorizonsOrderIndicators.h
	battle/FrozenStatusPresentation.h
	battle/FrozenApplicationFeedback.h
	battle/StackInfoStatusPresentation.h
	battle/BattleInterface.h
	battle/CreatureContinuationUI.h
	battle/BattleObstacleController.h
	battle/BattleOverlayLogVisualizer.h
	battle/BattleProjectileController.h
	battle/ProjectileFlightLifecycle.h
	battle/DirectionalMissileFrames.h
	battle/AnimationPhaseStart.h
	battle/BattleRenderer.h
	battle/BattleResultWindow.h
	battle/BattleResultReply.h
	battle/BattleSidePanel.h
	battle/BattleSiegeController.h
	battle/BattleStacksController.h
	battle/ShieldPresentation.h
	battle/AerialSupremacyReturnPresentation.h
	battle/BattleStackColorPresentation.h
	battle/SummonLifetimePresentation.h
	battle/BattleTargetSelectionPanel.h
	battle/BattleWindow.h
	battle/SylvanAmbushWaitButton.h
	battle/PassiveFactionSkillPresentation.h
	battle/CurrentFactionSkillPresentation.h
	battle/NewHorizonsRealityWarpPreview.h
	battle/CreatureAnimation.h
	battle/CreatureAnimationGroups.h
	battle/HeroInfoWindow.h
	battle/QuickSpellPanel.h
	battle/StackInfoBasicPanel.h
	battle/StackTemporaryStatusPresenter.h
	battle/ArcaneInspirationPresentation.h
	battle/StackQueue.h
	battle/UnitActionPanel.h

	gui/CIntObject.h
	gui/CursorHandler.h
	gui/EventDispatcher.h
	gui/EventsReceiver.h
	gui/InterfaceObjectConfigurable.h
	gui/FramerateManager.h
	gui/MouseButton.h
	gui/Shortcut.h
	gui/ShortcutHandler.h
	gui/TextAlignment.h
	gui/WindowHandler.h
	gui/MainThreadTaskQueue.h

	lobby/BattleOnlyModeTab.h
	lobby/CBonusSelection.h
	lobby/CCampaignInfoScreen.h
	lobby/CLobbyScreen.h
	lobby/CSavingScreen.h
	lobby/CScenarioInfoScreen.h
	lobby/CSelectionBase.h
	lobby/TurnOptionsTab.h
	lobby/ExtraOptionsTab.h
	lobby/OptionsTab.h
	lobby/OptionsTabBase.h
	lobby/RandomMapTab.h
	lobby/SelectionTab.h

	mainmenu/CCampaignScreen.h
	mainmenu/CMainMenu.h
	mainmenu/ReleaseUpdatePolicy.h
	mainmenu/ReleaseUpdateTransport.h
	mainmenu/ReleaseUpdateController.h
	mainmenu/CPrologEpilogVideo.h
	mainmenu/CreditsScreen.h
	mainmenu/CHighScoreScreen.h
	mainmenu/CStatisticScreen.h

	mapView/IMapRendererContext.h
	mapView/IMapRendererObserver.h
	mapView/MapRenderer.h
	mapView/MapRendererContext.h
	mapView/MapRendererContextState.h
	mapView/MapView.h
	mapView/MapViewActions.h
	mapView/MapViewCache.h
	mapView/CachedMapBands.h
	mapView/MapViewController.h
	mapView/MapTransitionSnapshotTask.h
	mapView/MapViewModel.h
	mapView/mapHandler.h
	mapView/MapOverlayLogVisualizer.h

	netlag/NetworkLagCompensator.h
	netlag/NetworkLagReplyState.h
	netlag/NetworkLagReplyStateControl.h
	netlag/NetworkLagRollbackCopy.h
	netlag/PreparedNetworkLagRetirement.h
	netlag/NetworkLagPredictedPack.h
	netlag/NetworkLagPredictionTestVisitor.h
	netlag/NetworkLagReplyPrediction.h
	netlag/PackRollbackGeneratorVisitor.h

	replay/GameplayReplayer.h
	replay/ClientPacketReceiveSession.h
	replay/OwnedRecipientCaptureMetadata.h
	replay/ClientReceiveAccess.h
	replay/ClientReplaySessionReadiness.h
	replay/PreparedClientBattleReplay.h
	replay/ReplayAbortOverlay.h
	replay/ReplayPackFilter.h
	replay/ReplaySelectionWindow.h

	render/AssetGenerator.h
	render/SupportTentArt.h
	render/SupportTentFrameLayers.h
	render/SupportTentIconArt.h
	render/CAnimation.h
	render/CBitmapHandler.h
	render/CDefFile.h
	render/ColorFilter.h
	render/Colors.h
	render/EFont.h
	render/Graphics.h
	render/ICacheableAsset.h
	render/ICursor.h
	render/IFont.h
	render/IImageLoader.h
	render/ImageLocator.h
	render/OutlineMask.h
	render/IRenderHandler.h
	render/ReachCursor.h
	render/hdEdition/HdImageLoader.h
	render/hdEdition/PakLoader.h
	render/hdEdition/DdsFormat.h

	globalLobby/GlobalLobbyClient.h
	globalLobby/GlobalLobbyDefines.h
	globalLobby/GlobalLobbyAddChannelWindow.h
	globalLobby/GlobalLobbyInviteWindow.h
	globalLobby/GlobalLobbyLoginWindow.h
	globalLobby/GlobalLobbyRoomWindow.h
	globalLobby/GlobalLobbyServerSetup.h
	globalLobby/GlobalLobbyObserver.h
	globalLobby/GlobalLobbyWidget.h
	globalLobby/GlobalLobbyWindow.h

	widgets/Buttons.h
	widgets/CComponent.h
	widgets/CComponentHolder.h
	widgets/CExchangeController.h
	widgets/CGarrisonInt.h
	widgets/MarchLeftIndicator.h
	widgets/MarchLeftWarning.h
	widgets/NewHorizonsLeadershipReadback.h
	widgets/LeadershipEfficiencyBadge.h
	widgets/LeadershipEfficiencyPresentation.h
	widgets/CreatureCostBox.h
	widgets/ComboBox.h
	widgets/ControllerActionButton.h
	widgets/CTextInput.h
	widgets/GraphicalPrimitiveCanvas.h
	widgets/Images.h
	widgets/CreaturePreviewFit.h
	widgets/MiscWidgets.h
	widgets/NewHorizonsMoraleLuckPresentation.h
	widgets/CViewport.h
	widgets/ObjectLists.h
	widgets/TextControls.h
	widgets/Scrollable.h
	widgets/Slider.h
	widgets/CArtifactsOfHeroBase.h
	widgets/SupportEquipmentPresentation.h
	widgets/CartStoresPresentation.h
	widgets/CArtifactsOfHeroMain.h
	widgets/CArtifactsOfHeroKingdom.h
	widgets/CArtifactsOfHeroAltar.h
	widgets/CArtifactsOfHeroMarket.h
	widgets/CArtifactsOfHeroBackpack.h
	widgets/IVideoHolder.h
	widgets/RadialMenu.h
	widgets/VideoWidget.h
	widgets/markets/CAltarArtifacts.h
	widgets/markets/CAltarCreatures.h
	widgets/markets/CArtifactsBuying.h
	widgets/markets/CArtifactsSelling.h
	widgets/markets/CFreelancerGuild.h
	widgets/markets/CMarketResources.h
	widgets/markets/CTransferResources.h
	widgets/markets/CMarketBase.h
	widgets/markets/TradePanels.h

	windows/CCastleInterface.h
	windows/FortRecruitmentPresentation.h
	windows/FortCompactCreatureLayout.h
	windows/TownGrowthPresentation.h
	windows/TownStructureStateFrames.h
	windows/CCreatureWindow.h
	windows/CreatureUpgradeConfirmation.h
	windows/CStackExperienceDetailsWindow.h
	windows/CExchangeWindow.h
	windows/ExchangeSecondarySkillSlots.h
	windows/CHeroOverview.h
	windows/HeroStartingPreview.h
	windows/HeroSpecialtyPresentation.h
	windows/HeroWindowLabelText.h
	windows/HeroClassLean.h
	windows/HeroStatRowLayout.h
	windows/HeroCapabilityText.h
	windows/SpellSchoolBadge.h
	windows/HeroClassLeanIndicator.h
	windows/HeroExperienceBar.h
	windows/CHeroWindow.h
	windows/HeroGrowthWindow.h
	windows/HeroGrowthPerkPresentation.h
	windows/HeroSkillOddsWindow.h
	windows/HeroTemporaryEffects.h
	windows/HeroTemporaryEffectsWindow.h
	windows/NewHorizonsPerkBrowser.h
	windows/NewHorizonsCapturedPerkIcons.h
	windows/NewHorizonsSylvanAlliancePerkIcons.h
	windows/NewHorizonsSylvanHybridPerkIcons.h
	windows/NewHorizonsPerkIcons.h
	windows/NewHorizonsPerkHelp.h
	windows/NewHorizonsSkillPresentation.h
	windows/NewHorizonsCurrentSkillPresentation.h
	windows/SylvanFactionStatusPresentation.h
	windows/CreatureBonusStatusPresentation.h
	windows/CreatureDefensePresentation.h
	windows/CreatureStatLayout.h
	windows/CreatureSupplementalStats.h
	windows/NewHorizonsPerkAvailability.h
	windows/NewHorizonsBuildingVisitHelp.h
	windows/NewHorizonsGuildSpellHelp.h
	windows/NewHorizonsOrderBadgeHelp.h
	windows/NewHorizonsCreatureAbilityHelp.h
	windows/SpellPointPresentation.h
	windows/HeroMasteryWindow.h
	windows/HeroMasteryDialogState.h
	windows/CKingdomInterface.h
	windows/CMessage.h
	windows/CMapOverview.h
	windows/CMarketWindow.h
	windows/CPuzzleWindow.h
	windows/CJournalWindow.h
	windows/CQuestLog.h
	windows/CScenarioEventJournal.h
	windows/SpellbookEntryPresentation.h
	windows/CSpellWindow.h
	windows/SpellbookPrayers.h
	windows/CTutorialWindow.h
	windows/wiki/WikiCommon.h
	windows/wiki/WikiWindow.h
	windows/wiki/WikiMarkdown.h
	windows/wiki/markdown/MDParser.h
	windows/wiki/markdown/MDRenderer.h
	windows/wiki/markdown/MDWidgets.h
	windows/wiki/WikiCreatureContent.h
	windows/wiki/WikiHeroContent.h
	windows/wiki/WikiArtifactContent.h
	windows/wiki/WikiModContent.h
	windows/wiki/WikiTownContent.h
	bugreport/BugReportData.h
	bugreport/BugReportDraft.h
	windows/BugReportWindow.h
	windows/BugReportNoticeWindow.h
	windows/BugReportLogWindow.h
	windows/BugReportTextInput.h
	windows/CWindowObject.h
	windows/CreaturePurchaseCard.h
	windows/GUIClasses.h
	windows/CLevelWindow.h
	windows/CFourOfferLevelWindow.h
	windows/LevelUpChoiceCards.h
	windows/NewHorizonsMusterUI.h
	windows/InfoWindows.h
	windows/CaravanTownButton.h
	windows/CaravanWindow.h
	windows/QuickRecruitmentWindow.h
	windows/CHeroBackpackWindow.h
	windows/CWindowWithArtifacts.h
	windows/settings/GeneralOptionsTab.h
	windows/settings/OtherOptionsTab.h
	windows/settings/SettingsMainWindow.h
	windows/settings/BattleOptionsTab.h
	windows/settings/AdventureOptionsTab.h
	windows/settings/KeyBindingsWindow.h

	xBRZ/xbrz.h
	xBRZ/xbrz_tools.h

	ArtifactsUIController.h
	CMT.h
	CPlayerInterface.h
	GameEngine.h
	GameEngineUser.h
	GameInstance.h
	Translator.h
	PlayerLocalState.h
	CServerHandler.h
	Client.h
	InitialAutofightTask.h
	ClientGameplayRetirement.h
	PerfTrace.h
	ClientCommandManager.h
	ClientNetPackVisitors.h
	ClientInterfaceEvents.h
	HeroMovementController.h
	GameChatHandler.h
	LobbyClientNetPackVisitors.h
	ServerRunner.h
	resource.h
	UIHelper.h
	NewHorizonsNecromancyText.h
	Discord.h
)

if(IOS)
	set(vcmiclientcommon_SRCS ${vcmiclientcommon_SRCS}
		ios/utils.mm
	)
	set(vcmiclientcommon_HEADERS ${vcmiclientcommon_HEADERS}
		ios/utils.h
	)
endif()

assign_source_group(${vcmiclientcommon_SRCS} ${vcmiclientcommon_HEADERS})
add_library(vcmiclientcommon STATIC ${vcmiclientcommon_SRCS} ${vcmiclientcommon_HEADERS})

if(WIN32)
	set_target_properties(vcmiclientcommon
		PROPERTIES
			OUTPUT_NAME "VCMI_vcmiclientcommon"
			PROJECT_LABEL "VCMI_vcmiclientcommon"
	)
	set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT vcmiclientcommon)
	target_compile_definitions(vcmiclientcommon PRIVATE WINDOWS_IGNORE_PACKING_MISMATCH)
elseif(IOS)
	target_link_libraries(vcmiclientcommon PRIVATE
		iOS_utils
	)
endif()

target_link_libraries(vcmiclientcommon PRIVATE vcmiservercommon)

# Public release checks use the platform HTTPS implementation, never a shell.
if(WIN32)
	target_link_libraries(vcmiclientcommon PRIVATE winhttp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	find_package(CURL REQUIRED)
	target_link_libraries(vcmiclientcommon PRIVATE CURL::libcurl)
endif()

target_link_libraries(vcmiclientcommon PUBLIC
		vcmi ${VCMI_MEDIA_BACKEND}
)

# render/ holds the parts both backends share, and the few SDL calls that were renamed
# between SDL2 and SDL3 are selected there with #ifdef VCMI_SDL3
if(ENABLE_SDL3)
	target_compile_definitions(vcmiclientcommon PUBLIC VCMI_SDL3)
endif()

if(ENABLE_VIDEO)
	target_compile_definitions(vcmiclientcommon PRIVATE ENABLE_VIDEO)
endif()

target_include_directories(vcmiclientcommon PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}
)

if(VCMI_PORTMASTER)
	target_compile_definitions(vcmiclientcommon PRIVATE VCMI_PORTMASTER)
endif()

if (ENABLE_DISCORD)
	if(USING_CONAN)
		# don't search for libs in system locations
		set(findOptions NO_CMAKE_SYSTEM_PATH NO_SYSTEM_ENVIRONMENT_PATH)
	endif()
	find_package(fmt ${findOptions})
	find_package(glaze ${findOptions})

	add_subdirectory(lib/discord-presence)
	target_link_libraries(vcmiclientcommon PRIVATE discord-rpc)
	target_compile_definitions(vcmiclientcommon PRIVATE ENABLE_DISCORD)
endif()

vcmi_set_output_dir(vcmiclientcommon "")
enable_pch(vcmiclientcommon)
nh_enable_unity_build(vcmiclientcommon)

# Test-only alternate owner object. The ordinary archive member remains unchanged;
# the dedicated executable supplies this same implementation exactly once.
if(ENABLE_NH_OWNED_PREPARATION_INTEGRATION)
	add_library(nhOwnedPreparationClientCaptureAudit OBJECT EXCLUDE_FROM_ALL
		replay/ClientOwnedBattleFrames.cpp NetPacksLobbyClient.cpp)
	target_include_directories(nhOwnedPreparationClientCaptureAudit PRIVATE
		$<TARGET_PROPERTY:vcmiclientcommon,INCLUDE_DIRECTORIES>)
	target_compile_definitions(nhOwnedPreparationClientCaptureAudit PRIVATE
		$<TARGET_PROPERTY:vcmiclientcommon,COMPILE_DEFINITIONS> NH_OWNED_PREPARATION_SIMULATION_AUDIT)
	target_compile_options(nhOwnedPreparationClientCaptureAudit PRIVATE
		$<TARGET_PROPERTY:vcmiclientcommon,COMPILE_OPTIONS>)
	target_link_libraries(nhOwnedPreparationClientCaptureAudit PRIVATE vcmi)
endif()
