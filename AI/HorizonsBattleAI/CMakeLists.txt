add_library(HorizonsBattleAI OBJECT HorizonsBattleAI.cpp DecisionCensus.cpp DecisionCensus.h DeploymentPlan.cpp DeploymentPlan.h OrderForecast.cpp OrderForecast.h StanceForecast.cpp StanceForecast.h RoundOutlook.cpp RoundOutlook.h SpellAims.cpp SpellAims.h SpellForecast.cpp SpellForecast.h AttackForecast.cpp AttackForecast.h OpportunityTolls.cpp OpportunityTolls.h PathHazards.cpp PathHazards.h ShooterDisengagement.cpp ShooterDisengagement.h SiegeTactics.cpp SiegeTactics.h HeroActions.cpp PlayLevels.cpp PlayLevels.h SupportMachines.cpp Deployment.cpp BeastValuations.cpp BeastValuations.h CastFollowUps.cpp CastFollowUps.h LastTroops.cpp LastTroops.h
	EnchantedAttackChoice.cpp EnchantedAttackChoice.h RejectionRecovery.cpp RejectionRecovery.h HorizonsBattleAI.h HeroActions.h SupportMachines.h StdInc.h)
target_compile_definitions(HorizonsBattleAI PRIVATE VCMI_DLL=1)
target_link_libraries(HorizonsBattleAI PRIVATE vcmiMain)
target_include_directories(HorizonsBattleAI PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
vcmi_set_output_dir(HorizonsBattleAI "AI")
enable_pch(HorizonsBattleAI)
