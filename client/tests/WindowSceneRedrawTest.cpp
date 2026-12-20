/*
 * WindowSceneRedrawTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "../gui/WindowHandler.h"

#include <iostream>
#include <stdexcept>

struct Renderable
{
	int paints = 0;
	bool active = true;
	void showAll() { ++paints; }
	bool isActive() const { return active; }
};

// A widget that draws from an owner it does not own, like a battle queue box reading its
// battle interface's stacks controller. Painting after the owner is released is the crash.
struct OwnerBound
{
	const bool * ownerAlive;
	bool active = true;
	int paints = 0;
	bool isActive() const { return active; }
	void showAll()
	{
		if(!*ownerAlive)
			throw std::runtime_error("A parked widget painted from its released owner");
		++paints;
	}
};

static void require(bool condition, const char * message)
{
	if(!condition)
		throw std::runtime_error(message);
}

int main()
{
	try
	{
		SceneRedrawState<Renderable> state;
		Renderable oldBattle;
		Renderable newScene;
		state.request(&oldBattle);
		state.request(&oldBattle);
		state.clearScene(); // Same scheduling operation used by WindowHandler::clear.
		require(state.fullRedrawRequested(), "Scene teardown must request a complete repaint");
		for(auto * object : state.takePending())
			object->showAll();
		if(state.fullRedrawRequested())
			newScene.showAll();
		state.finishFrame();
		require(oldBattle.paints == 0 && newScene.paints == 1,
			"Externally retained old battle must not repaint over the new scene");
		require(!state.fullRedrawRequested(), "Completed frame must consume full repaint request");

		state.request(&newScene);
		state.request(&newScene);
		auto pending = state.takePending();
		require(pending.size() == 1 && pending.front() == &newScene,
			"Ordinary deferred paints must retain order and deduplicate");
		pending.front()->showAll();
		require(newScene.paints == 2, "Ordinary deferred paints must still execute");
		require(state.takePending().empty(), "Consumed deferred paints must not repeat");

		state.request(&oldBattle);
		state.request(&newScene);
		state.cancel(&oldBattle);
		pending = state.takePending();
		require(pending.size() == 1 && pending.front() == &newScene,
			"Cancellation must remove only the specified retained object");
		state.cancel(&oldBattle); // Empty-queue fast path remains safe.
		state.clearScene();
		state.clearScene();
		require(state.takePending().empty() && state.fullRedrawRequested(),
			"Repeated teardown must remain empty and request full repaint");

		// All-computer battle end: the last death queues the battle queue's repaint from the
		// network thread, then the battle window is popped (deactivated, parked until the frame
		// ends) and its interface released. The next frame must not paint the parked box.
		{
			SceneRedrawState<OwnerBound> battleScene;
			bool battleInterfaceAlive = true;
			OwnerBound queueBox{&battleInterfaceAlive};
			OwnerBound adventureLabel{&battleInterfaceAlive};
			battleScene.request(&queueBox);
			queueBox.active = false; // popWindow deactivates the window and its children
			battleInterfaceAlive = false; // CPlayerInterface::battleInt.reset()
			adventureLabel.ownerAlive = &adventureLabel.active; // independent of the battle
			battleScene.request(&adventureLabel);
			auto drawable = battleScene.takeDrawable();
			require(drawable.size() == 1 && drawable.front() == &adventureLabel,
				"A repaint queued before its window was popped must be dropped; others must stay");
			for(auto * object : drawable)
				object->showAll();
			require(queueBox.paints == 0 && adventureLabel.paints == 1, "Only the active widget paints");
			require(battleScene.takeDrawable().empty(), "Dropped repaints must not come back");

			queueBox.active = true; // reactivated before the frame: it paints as usual
			battleInterfaceAlive = true;
			battleScene.request(&queueBox);
			drawable = battleScene.takeDrawable();
			require(drawable.size() == 1 && drawable.front() == &queueBox, "An active widget keeps its repaint");
		}

		std::cout << "Window scene redraw lifecycle: all checks passed\n";
		return 0;
	}
	catch(const std::exception & error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
