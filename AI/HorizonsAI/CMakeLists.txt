add_library(HorizonsAI OBJECT HorizonsAI.cpp HorizonQueries.cpp AdventurePlanner.cpp TownDevelopment.cpp
	Exploration.cpp GuardForecast.cpp Governance.cpp Reinforcements.cpp KingdomReport.cpp Marketplace.cpp
	Regions.cpp RewardRows.cpp Strategy.cpp ArmyRefit.cpp BattleRecord.cpp Threats.cpp RouteBook.cpp)
target_compile_definitions(HorizonsAI PRIVATE VCMI_DLL=1)
target_link_libraries(HorizonsAI PRIVATE vcmiMain)
vcmi_set_output_dir(HorizonsAI "AI")
enable_pch(HorizonsAI)
