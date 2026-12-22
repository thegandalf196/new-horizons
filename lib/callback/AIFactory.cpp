/*
 * AIFactory.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "AIFactory.h"

#include "CGlobalAI.h"

#ifdef ENABLE_NULLKILLER2_AI
#  include "../../AI/Nullkiller2/AIGateway.h"
#endif
#ifdef ENABLE_STUPID_AI
#  include "../../AI/StupidAI/StupidAI.h"
#endif
#ifdef ENABLE_BRIDGE_AI
#  include "../../AI/BridgeAI/BridgeAI.h"
#endif
#include "../../AI/EmptyAI/CEmptyAI.h"
#include "../../AI/HorizonsAI/HorizonsAI.h"
#include "../../AI/HorizonsBattleAI/HorizonsBattleAI.h"

std::shared_ptr<CGlobalAI> AIFactory::createAdventureAI(const std::string & name)
{
	logGlobal->info("Creating adventure AI %s", name);

	if(name == "HorizonsAI")
	{
		auto controller = std::make_shared<HorizonsAI>();
		controller->dllName = name;
		return controller;
	}
#ifdef ENABLE_BRIDGE_AI
	if(name == "BridgeAI")
	{
		auto controller = std::make_shared<BridgeAI>();
		controller->dllName = name;
		return controller;
	}
#endif
	if(name == "Nullkiller2")
	{
#ifdef ENABLE_NULLKILLER2_AI
		auto ret = std::make_shared<NK2AI::AIGateway>();
		ret->dllName = name;
		return ret;
#else
		logGlobal->warn("Saved controller %s is unavailable. Selecting HorizonsAI.", name);
		return createAdventureAI("HorizonsAI");
#endif
	}

	auto ret = std::make_shared<CEmptyAI>();
	ret->dllName = name;
	return ret;
}

std::shared_ptr<CBattleGameInterface> AIFactory::createBattleAI(const std::string & name)
{
	logGlobal->info("Creating battle AI %s", name);
	if(name == "HorizonsBattleAI")
		return std::make_shared<HorizonsBattleAI>();

	if(name == "BattleAI" || name == "BattleAIBeamOne" || name == "BattleAIQuick" || name == "BattleAIUnlimitedReference")
	{
		logGlobal->warn("Saved controller %s is unavailable. Selecting HorizonsBattleAI.", name);
		return createBattleAI("HorizonsBattleAI");
	}

	if(name == "StupidAI")
#ifdef ENABLE_STUPID_AI
		return std::make_shared<CStupidAI>();
#else
	{
		logGlobal->warn("Saved controller %s is unavailable. Selecting HorizonsBattleAI.", name);
		return createBattleAI("HorizonsBattleAI");
	}
#endif

	// Older saves can still supply this name directly to the factory.
	if(name == "MMAI")
	{
		logGlobal->warn("Saved controller %s is unavailable. Selecting HorizonsBattleAI.", name);
		return createBattleAI("HorizonsBattleAI");
	}

	return std::make_shared<CEmptyAI>();
}

bool AIFactory::isAvailableAdventureAI(const std::string & name)
{
	if(name == "EmptyAI" || name == "HorizonsAI")
		return true;
#ifdef ENABLE_BRIDGE_AI
	if(name == "BridgeAI")
		return true;
#endif
#ifdef ENABLE_NULLKILLER2_AI
	if(name == "Nullkiller2")
		return true;
#endif
	return false;
}

bool AIFactory::isAvailableBattleAI(const std::string & name)
{
	if(name == "HorizonsBattleAI" || name == "EmptyAI")
		return true;
#ifdef ENABLE_STUPID_AI
	if(name == "StupidAI")
		return true;
#endif
	return false;
}
