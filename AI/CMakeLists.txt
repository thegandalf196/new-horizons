#######################################
#        Add subdirectories           #
#######################################

# Combat AI's
if(ENABLE_STUPID_AI)
	add_subdirectory(StupidAI)
endif()

# Adventure AI's
add_subdirectory(EmptyAI)
add_subdirectory(HorizonsBattleAI)
add_subdirectory(HorizonsAI)
if(ENABLE_BRIDGE_AI)
	add_subdirectory(BridgeAI)
endif()

if(ENABLE_NULLKILLER2_AI)
	add_subdirectory(Nullkiller2)
endif()
