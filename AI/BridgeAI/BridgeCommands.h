/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BridgeJson.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include <functional>

class CCallback;
class CGHeroInstance;

namespace bridge
{
/// The server refused a request that this bridge considered worth sending.
struct ServerRefusal : std::runtime_error
{
	using std::runtime_error::runtime_error;
};

/// Sends requests for the worker thread and waits until the game has settled again.
class Submitter
{
public:
	virtual ~Submitter() = default;
	/// Runs `send` under the shared game-state lock. A Refusal thrown there means nothing was sent.
	/// Returns when every request it caused was answered and no movement or battle is running;
	/// throws ServerRefusal when the server refused one, Refusal when nothing was sent at all.
	virtual void submit(const std::function<void(CCallback &)> & send) = 0;
	/// Reads the settled state under the same lock.
	virtual void inspect(const std::function<void(CCallback &)> & read) = 0;
	/// The game asks something, a battle was fought in the last submit, or the turn is over.
	virtual bool questionOpen() = 0;
	virtual bool fought() = 0;
	virtual bool playing() = 0;
	/// While set, a teleport dialog is answered with the exit at this tile, if it offers it.
	virtual void expectExit(std::optional<int3> exit) = 0;
};

/// Paths of one hero, by the engine's own pathfinder over what the player has explored.
class Routes
{
	CPathsInfo info;
public:
	Routes(CCallback & cb, const CGHeroInstance & hero, int days);
	const CPathsInfo & paths() const { return info; }
	std::optional<CGPath> to(const int3 & pos) const;
	static bool fights(const CGPath & path);
};

/// Carries out one command and returns what is worth telling about it. Throws Refusal or ServerRefusal.
JsonNode runCommand(const std::string & name, Fields & fields, Submitter & submitter);
/// Walks every flying or water-walking hero that may not end the day where it stands to a legal
/// tile, then ends the turn.
JsonNode endTurn(Submitter & submitter);
std::vector<std::string> commandNames();
}
