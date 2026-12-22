# Development tooling: built only with ENABLE_BRIDGE_AI, never part of a package.
add_library(BridgeAI OBJECT BridgeAI.cpp BridgeJson.cpp BridgeChannel.cpp BridgeQueries.cpp BridgeCommands.cpp
	BridgeAsks.cpp Observation.cpp ArmyView.cpp)
target_compile_definitions(BridgeAI PRIVATE VCMI_DLL=1)
target_link_libraries(BridgeAI PRIVATE vcmiMain)
vcmi_set_output_dir(BridgeAI "AI")
enable_pch(BridgeAI)
