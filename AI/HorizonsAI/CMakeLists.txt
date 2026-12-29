add_library(HorizonsAI OBJECT HorizonsAI.cpp HorizonQueries.cpp Retreat.cpp AdventurePlanner.cpp TownDevelopment.cpp
	Exploration.cpp GuardForecast.cpp Governance.cpp Reinforcements.cpp KingdomReport.cpp Marketplace.cpp
	Regions.cpp RewardRows.cpp GuardStrength.cpp Strategy.cpp ArmyRefit.cpp BattleRecord.cpp Threats.cpp RouteBook.cpp Voyages.cpp
	Caravans.cpp TownVisits.cpp Artifacts.cpp MatchPlan.cpp DwellingGoal.cpp)
target_compile_definitions(HorizonsAI PRIVATE VCMI_DLL=1)
target_link_libraries(HorizonsAI PRIVATE vcmiMain)
vcmi_set_output_dir(HorizonsAI "AI")
enable_pch(HorizonsAI)
