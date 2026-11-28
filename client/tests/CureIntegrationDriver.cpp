/* License: GNU General Public License v2.0 or later; see license.txt. */
#include "StdInc.h"
#include "CureIntegrationDriver.h"
#include "CureIntegrationBootstrap.h"
#include "CureCallbackRequestLease.h"
#include "../CPlayerInterface.h"
#include "../CServerHandler.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../battle/BattleInterface.h"
#include "../battle/BattleActionsController.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsFrozen.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/texts/CGeneralTextHandler.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <optional>

namespace
{
void require(bool value, const char * reason)
{
	if(!value)
		throw std::runtime_error(reason);
}
}

struct CureIntegrationDriver::State
{
	CureIntegrationBootstrap bootstrap{std::getenv("NH_CURE_BOOTSTRAP")};
	std::string scenario;
	std::weak_ptr<BattleInterface> observedOwner;
	std::unique_ptr<CureCallbackRequestLease> lease;
	const std::chrono::steady_clock::time_point startupDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(180);
	std::optional<std::chrono::steady_clock::time_point> deadline;
	std::optional<uint32_t> targetId;
	bool awaitingReplacement = false;
	bool passed = false;

	State()
	{
		const auto * mode = std::getenv("NH_CURE_CALLBACK_CASE");
		require(mode, "Explicit NH_CURE_CALLBACK_CASE required");
		scenario = mode;
		require(scenario == "same-session" || scenario == "late-session" || scenario == "replaced-owner",
			"Unsupported Cure integration scenario");
	}

	void attach(const std::shared_ptr<BattleInterface> & battle)
	{
		require(battle->curInt && battle->curInt->cb && battle->actionsController,
			"Real player/controller required");
		observedOwner = battle;
		if(!deadline)
		{
			require(std::chrono::steady_clock::now() < startupDeadline, "Cure integration startup deadline expired");
			deadline = std::chrono::steady_clock::now() + std::chrono::seconds(180);
			awaitingReplacement = scenario == "replaced-owner";
			if(awaitingReplacement)
				std::cout << "Cure integration waiting for ordinary replacement owner\n";
		}
	}

	void submit(const std::shared_ptr<BattleInterface> & battle)
	{
		const auto callback = battle->getBattle();
		require(callback && callback->getBattle() && GAME->server().client, "Actual Cure battle/client required");
		const CStack * patient = nullptr;
		for(const auto * stack : callback->battleGetAllStacks(false))
			if(stack && stack->alive() && newHorizonsFrozen::isFrozen(*stack))
			{
				require(!patient, "Fixture must contain one Frozen target");
				patient = stack;
			}
		require(patient, "Requires actual Frozen fixture target");
		bootstrap.verifyFixtureTarget(*patient, *callback);
		lease = std::make_unique<CureCallbackRequestLease>(battle, *GAME->server().client);
		battle->actionsController->castThisSpell(SpellID(SpellID::CURE));
		require(battle->actionsController->heroSpellcastingModeActive(), "Ordinary Cure targeting failed");
		if(scenario == "late-session")
		{
			battle->actionsController->endCastingSpell();
			require(lease->requests == 0, "Cancelling target selection submitted a request");
			battle->actionsController->castThisSpell(SpellID(SpellID::CURE));
		}
		battle->actionsController->onHexLeftClicked(patient->getPosition());
		require(lease->requests == 1 && lease->spellRequests.size() == 1 && lease->endedBeforeSubmission,
			"Expected one direct request after ordinary endCastingSpell");
		const auto & action = lease->spellRequests.front();
		require(action.spell == SpellID(SpellID::CURE) && action.spellCureAffliction == SpellID::NONE
			&& action.spellCurePhysicalAffliction.empty() && !action.target.empty(),
			"Expected stack-only Cure request");
		targetId = patient->unitId();
	}

	void tick()
	{
		require(ENGINE->amIGuiThread(), "Cure integration tick must run on GUI thread");
		if(passed) return;
		const auto now = std::chrono::steady_clock::now();
		require(now < deadline.value_or(startupDeadline), "Cure integration bounded deadline expired");
		const auto current = CPlayerInterface::battleInt;
		if(!current) return;
		if(!deadline)
			attach(current);
		if(awaitingReplacement)
		{
			if(current == observedOwner.lock()) return;
			require(!lease && !targetId, "Replacement must precede Cure submission");
			awaitingReplacement = false;
			attach(current);
		}
		require(current == observedOwner.lock(), "Battle changed during Cure integration");
		if(targetId)
		{
			const auto * target = current->getBattle()->battleGetUnitByID(*targetId);
			require(target && target->alive(), "Submitted Cure lost its living patient");
			require(lease && lease->requests == 1, "Direct Cure submitted more than once");
			if(newHorizonsFrozen::isFrozen(*target)) return;
			require(!current->actionsController->heroSpellcastingModeActive(),
				"Accepted direct Cure retained target selection");
			lease.reset();
			passed = true;
			std::cout << "Cure direct target integration PASS: " << scenario << '\n';
			return;
		}
		if(!current->makingTurn()) return;
		bootstrap.verifyReplicatedFixture(*current->getBattle());
		submit(current);
	}
};

CureIntegrationDriver::CureIntegrationDriver(GameInstance & instance)
	: game(instance), state(std::make_shared<State>())
{
}

CureIntegrationDriver::~CureIntegrationDriver() = default;

void CureIntegrationDriver::detach() { state->lease.reset(); }
int CureIntegrationDriver::result() const { return state->passed ? 0 : 1; }
void CureIntegrationDriver::onGlobalLobbyInterfaceActivated() { game.onGlobalLobbyInterfaceActivated(); }
void CureIntegrationDriver::onShutdownRequested(bool ask) { game.onShutdownRequested(ask); }
void CureIntegrationDriver::onAppPaused() { game.onAppPaused(); }
bool CureIntegrationDriver::capturedAllEvents() { return game.capturedAllEvents(); }
bool CureIntegrationDriver::wantsFrameRendered() { return game.wantsFrameRendered(); }
void CureIntegrationDriver::onUpdate()
{
	game.onUpdate();
	try
	{
		state->tick();
		state->bootstrap.update();
	}
	catch(const std::exception & error)
	{
		std::cerr << "Cure direct target integration FAIL: " << error.what() << '\n';
		detach();
		throw GameShutdownException(); // Reuse ordinary main-loop cleanup, never bypass it.
	}
}
