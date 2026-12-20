/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../BattleActivationInputDispatch.h"
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
void require(bool condition, const char * message)
{
	if(!condition)
		throw std::runtime_error(message);
}

struct Fixture
{
	std::vector<std::string> events;
	int authoritativeCount = 30;
	int displayedCount = 30;
	int humanCount = -1;
	int aiCount = -1;
	bool controlsBlocked = false;
	bool ai = false;

	void dispatch(bool preparing, bool ready)
	{
		dispatchBattleActivationInput(preparing, ready,
			[&]() { events.push_back("reason"); },
			[&]() { controlsBlocked = true; events.push_back("prepare"); },
			[&]() { displayedCount = authoritativeCount; events.push_back("finish"); },
			[&]()
			{
				(ai ? aiCount : humanCount) = authoritativeCount;
				controlsBlocked = false;
				events.push_back("input");
			});
	}
};

void startSlotDamagePrecedesInput(bool ai)
{
	Fixture fixture;
	fixture.ai = ai;
	fixture.dispatch(true, false);
	require(fixture.controlsBlocked, "Preparation must block creature commands");
	require(fixture.humanCount == -1 && fixture.aiCount == -1,
		"Neither human nor AI may observe an actor before its activation effects");
	fixture.authoritativeCount = 29; // A later injury packet changes the real stack.
	fixture.dispatch(false, true);
	require(fixture.events == std::vector<std::string>{"reason", "prepare", "finish", "input"},
		"Ready must finish presentation before input without repeating activation metadata");
	require(fixture.displayedCount == 29, "Ready must expose the post-injury stack count");
	require((ai ? fixture.aiCount : fixture.humanCount) == 29,
		"The input recipient must observe post-injury strength");
	require(!fixture.controlsBlocked, "A surviving ready creature must regain controls");
}

void animationCompletionDoesNotRequestInput()
{
	Fixture fixture;
	fixture.dispatch(true, false);
	// Rendering can finish between preparation and the ready fence. The
	// dispatch has retained no input callback to run from that completion.
	fixture.events.push_back("animation-finished");
	require(fixture.humanCount == -1 && fixture.aiCount == -1 && fixture.controlsBlocked,
		"Finishing activation damage presentation must not release input early");
	fixture.authoritativeCount = 29;
	fixture.dispatch(false, true);
	require(fixture.events == std::vector<std::string>{"reason", "prepare", "animation-finished", "finish", "input"},
		"Only the server ready fence may complete the prepared input dispatch");
}

void legacyInputRemainsImmediate()
{
	Fixture fixture;
	fixture.dispatch(false, false);
	require(fixture.events == std::vector<std::string>{"reason", "input"},
		"Historical immediate activation keeps its existing callback order");
}

void deadActorReceivesNoReady()
{
	Fixture fixture;
	fixture.dispatch(true, false);
	fixture.authoritativeCount = 0; // The server sends no ready fence for this actor.
	require(fixture.controlsBlocked && fixture.humanCount == -1 && fixture.aiCount == -1,
		"Preparation must never synthesize input for a creature killed by activation effects");
	fixture.authoritativeCount = 7; // A different surviving actor's next activation.
	fixture.dispatch(true, false);
	fixture.dispatch(false, true);
	require(fixture.humanCount == 7 && fixture.displayedCount == 7,
		"The next actor's ready dispatch must expose its own current strength");
}
}

int main()
{
	startSlotDamagePrecedesInput(false);
	startSlotDamagePrecedesInput(true);
	animationCompletionDoesNotRequestInput();
	legacyInputRemainsImmediate();
	deadActorReceivesNoReady();
}
