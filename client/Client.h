/*
 * Client.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include <memory>
#include <vcmi/Environment.h>

#include "../lib/callback/IClient.h"
#include "../lib/callback/CGameInfoCallback.h"
#include "../lib/ConditionalWait.h"
#include "../lib/ResourceSet.h"
#include "BattleCallbackRegistry.h"
#include "InitialAutofightTask.h"


struct CPackForClient;
struct PackageApplied;
struct CPackForServer;
class IBattleEventsReceiver;
class CBattleGameInterface;
class CGameInterface;
class BattleAction;
class BattleInfo;
struct BankConfig;
class CCallback;
class CBattleCallback;

namespace events
{
	class EventBus;
}

class CClient;
class CBaseForCLApply;
class ClientPacketReceiveSession;

template<typename T>
class ThreadSafeVector
{
	using TLock = std::unique_lock<std::mutex>;
	std::vector<T> items;
	std::mutex mx;
	std::condition_variable cond;
	std::atomic<bool> isTerminating = false;

public:
	void requestTermination()
	{
		TLock lock(mx);
		isTerminating = true;
		items.clear();
		cond.notify_all();
	}

	void clear()
	{
		TLock lock(mx);
		items.clear();
		cond.notify_all();
	}

	/// A request queued after termination (e.g. an AI query answer racing
	/// gameplay teardown) is not stored: its waiter must be released, not block
	/// teardown forever.
	void pushBack(const T & item)
	{
		TLock lock(mx);
		if(isTerminating)
			return;
		items.push_back(item);
		cond.notify_all();
	}

	void waitWhileContains(const T & item)
	{
		TLock lock(mx);
		cond.wait(lock, [this, &item](){ return isTerminating || !vstd::contains(items, item);});

		if (isTerminating)
			throw TerminationRequestedException();
	}

	template<typename Predicate>
	bool containsIf(Predicate && predicate)
	{
		TLock lock(mx);
		return std::any_of(items.begin(), items.end(), predicate);
	}

	bool tryRemovingElement(const T & item) //returns false if element was not present
	{
		assert(!isTerminating);

		TLock lock(mx);
		auto itr = vstd::find(items, item);
		if(itr == items.end()) //not in container
		{
			return false;
		}

		items.erase(itr);
		cond.notify_all();
		return true;
	}
};

class CPlayerEnvironment : public Environment
{
public:
	PlayerColor player;
	CClient * cl;
	std::shared_ptr<CCallback> mainCallback;

	CPlayerEnvironment(PlayerColor player_, CClient * cl_, std::shared_ptr<CCallback> mainCallback_);
	const Services * services() const override;
	const BattleCb * battle(const BattleID & battle) const override;
	const GameCb * game() const override;
};

/// Complete set of gameplay state that CClient operates on.
/// Swapped out as a whole while a replay is being shown, so that the live game is left untouched.
struct ClientSession
{
	std::shared_ptr<CGameState> gamestate;
	std::map<PlayerColor, std::shared_ptr<CGameInterface>> playerint;
	std::map<PlayerColor, std::shared_ptr<CBattleGameInterface>> battleints;
	std::map<PlayerColor, std::vector<std::shared_ptr<IBattleEventsReceiver>>> additionalBattleInts;
	std::map<PlayerColor, std::shared_ptr<CBattleCallback>> battleCallbacks;
	/// Every callback each ongoing battle was started on; battleFinished ends exactly these.
	BattleCallbackRegistry<BattleID, CBattleCallback> battleRegistrations;
	std::map<PlayerColor, std::shared_ptr<CPlayerEnvironment>> playerEnvironments;
	std::set<PlayerColor> advInterfaceReadySent;
};

/// Class which handles client - server logic
class CClient : public Environment, public IClient, public ClientSession
{
	std::atomic<int> requestCounter = 1; // Adventure, battle and query-answer threads all send requests.

public:
	std::unique_ptr<BattleAction> currentBattleAction;

	CClient();
	~CClient();

	const Services * services() const override;
	const BattleCb * battle(const BattleID & battle) const override;
	const GameCb * game() const override;

	std::shared_ptr<CGameState> gameStatePtr() { return gamestate; }
	CGameState & gameState() { return *gamestate; }
	const CGameState & gameState() const { return *gamestate; }
	IGameInfoCallback & gameInfo();

	void newGame(std::shared_ptr<CGameState> gameState);
	void loadGame(std::shared_ptr<CGameState> gameState);

	struct GameplaySource
	{
		const CClient * client;
		std::shared_ptr<CGameState> world;
		std::shared_ptr<InitialAutofightTask> task;
	};
	GameplaySource retainGameplaySource() const;
	bool matchesGameplaySource(const GameplaySource & source) const;
	bool matchesRetiredGameplaySource(const GameplaySource & source) const;
	bool pollInitialAutofight();
	void initialAutofightRequestRealized(const PackageApplied & receipt);
	bool canStartInitialAutofight() const;
	bool startInitialAutofight(const std::shared_ptr<CBattleGameInterface> & controller,
		const std::shared_ptr<CBattleCallback> & callback, BattleID battle, std::optional<uint32_t> unit);
	/// Called with interfaceMutex owned; releases it for the actual worker join.
	bool drainInitialAutofight();
	void endNetwork();
	bool finishGameplay();
	bool cancelOwnedRecipientPreparation(const std::string & reason);
	bool endGame();

	void initMapHandler();
	void initPlayerEnvironments();
	void initPlayerInterfaces();
	std::string aiNameForPlayer(const PlayerSettings & ps, bool battleAI) const; //empty means no AI -> human
	std::string aiNameForPlayer(bool battleAI) const;
	void installNewPlayerInterface(std::shared_ptr<CGameInterface> gameInterface, PlayerColor color, bool battlecb = false);
	void installNewBattleInterface(std::shared_ptr<CBattleGameInterface> battleInterface, PlayerColor color, bool needCallback = true);

	//Set of metrhods that allows adding more interfaces for this player that'll receive game event call-ins.
	void registerBattleInterface(std::shared_ptr<IBattleEventsReceiver> battleEvents, PlayerColor color);
	void unregisterBattleInterface(std::shared_ptr<IBattleEventsReceiver> battleEvents, PlayerColor color);

	ThreadSafeVector<int> waitingRequest;

	/// While set, this client only observes a replay and must not send anything to the server
	std::atomic<bool> observerMode = false;

	void handleReceivedPack(CPackForClient & pack, ClientPacketReceiveSession & receive);
	void handlePack(CPackForClient & pack); //applies the given pack and deletes it
	/// True while any thread applies a pack, so a worker can tell a busy packet thread from an idle one.
	static bool applyingPack();

	/// Applies the pack on gamestate only, without notifying any interface.
	/// Used by the replay system to fast-forward to the turn that shall be shown.
	/// Just like handlePack(), the caller must already hold the interface mutex.
	void applyPackSilently(CPackForClient & pack);

	/// Replaces the entire gameplay state of this client and returns the previous one
	ClientSession swapSession(ClientSession replacement);

	/// Creates a callback and a human interface for a single player of the currently installed gamestate.
	/// Unlike initPlayerInterfaces() this never creates any AI and never talks to the server.
	void installObserverInterface(PlayerColor color);

	int sendRequest(const CPackForServer & request, PlayerColor player, bool waitTillRealize) override; //returns ID given to that request
	int nextRequestID() override;
	bool awaitsRequestsBefore(int requestID) override;
	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor player, const BattleID & battleID, const BattleStateInfoForRetreat & battleState) override;

	void battleStarted(const BattleID & battle);
	void battleDeploymentPhaseChanged(const BattleID & battle);
	void battleFinished(const BattleID & battleID);
	void startPlayerBattleAction(const BattleID & battleID, PlayerColor color, ClientPacketReceiveSession * receive = nullptr);

	friend class CCallback; //handling players actions
	friend class CBattleCallback; //handling players actions

	void removeGUI() const;

private:
	std::shared_ptr<InitialAutofightTask> initialAutofight = std::make_shared<InitialAutofightTask>();
	void applyClientPacket(CPackForClient & pack, ClientPacketReceiveSession * receive);
	std::optional<PlayerColor> findPlayerColorForSpectatorInterface() const;
	void retireStaleBattleRegistrations(const BattleID & battleID);
};
