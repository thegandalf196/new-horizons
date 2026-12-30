/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/callback/CAdventureAI.h"
#include "BridgeChannel.h"
#include "BridgeCommands.h"
#include "BridgeQueries.h"
#include "Observation.h"
#include <condition_variable>
#include <mutex>
#include <shared_mutex>
#include <thread>

/// Development tool: a seat whose adventure decisions come from another program over a local
/// socket. Battles are fought by the ordinary battle controller.
///
/// The game's callbacks arrive on its network thread and only record what happened. One worker
/// thread owns the conversation: it waits without holding any lock, reads the game state under the
/// shared lock, and sends the same requests as the interface does, so the server validates all of
/// them. See docs/developers/AI.md.
class BridgeAI final : public CAdventureAI, private bridge::Submitter
{
public:
	/// What a shipped library must not contain; the packaging checks look for this text.
	static constexpr const char * MARKER = "NH_BRIDGE_AI_SEAT";
	static constexpr int PROTOCOL = 1;

	~BridgeAI() override;
	void initGameInterface(std::shared_ptr<Environment> environment, std::shared_ptr<CCallback> callback) override;
	std::string getBattleAIName() const override { return "HorizonsBattleAI"; }
	void finish() override;

	void heroChoicePending(const CGHeroInstance * hero) override;
	HeroChoiceAsker heroChoices;
	void yourTurn(QueryID id) override;
	void playerEndsTurn(PlayerColor player) override;
	void gameOver(PlayerColor player, const EVictoryLossCheckResult & result) override;
	void requestSent(const CPackForServer * pack, int request) override;
	void requestRealized(PackageApplied * receipt) override;
	void playerBlocked(int reason, bool start) override;
	void battleStart(const BattleID & battle, const CCreatureSet * army1, const CCreatureSet * army2, int3 pos,
		const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed) override;
	void battleEnd(const BattleID & battle, const BattleResult * result, QueryID id) override;
	void battleEnded() override;

	void heroGotLevel(const CGHeroInstance * hero, PrimarySkill gained, std::vector<SecondarySkill> & skills,
		const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID id) override;
	void heroGotFourOfferLevel(const CGHeroInstance * hero, PrimarySkill gained,
		const newHorizonsHeroes::FourOfferProgressionOffer & offer, QueryID id, bool reroll, QueryID replaces, int slot) override;
	void heroGotMastery(const newHorizonsHeroes::MasteryOffer & offer, QueryID id) override;
	void heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer & offer, QueryID id) override;
	void heroGotChampionClass(const CGHeroInstance * hero, QueryID id) override;
	void commanderGotLevel(const CCommanderInstance * commander, std::vector<ui32> skills, QueryID id) override;
	void showBlockingDialog(const std::string & text, const std::vector<Component> & items, QueryID id, int sound,
		bool selection, bool cancel, bool safeToAutoaccept) override;
	void showGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down, bool removable, QueryID id, const MetaString & title) override;
	void showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel, TTeleportExitsList exits, bool impassable, QueryID id) override;
	void showMapObjectSelectDialog(QueryID id, const Component & icon, const MetaString & title, const MetaString & description,
		const std::vector<ObjectInstanceID> & objects) override;
	void heroExchangeStarted(ObjectInstanceID left, ObjectInstanceID right, QueryID id) override;
	void showRecruitmentDialog(const CGDwelling * dwelling, const CArmedInstance * army, int level, QueryID id) override;
	void showTavernWindow(const CGObjectInstance * object, const CGHeroInstance * visitor, QueryID id) override;
	void showUniversityWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID id) override;
	void showMarketWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID id) override;
	std::optional<BattleAction> makeSurrenderRetreatDecision(const BattleID & battle, const BattleStateInfoForRetreat & state) override;

	void showInfoDialog(EInfoWindowMode mode, const std::string & text, const std::vector<Component> & items, int sound) override;
	void objectRemoved(const CGObjectInstance * object, const PlayerColor & initiator) override;
	void objectPropertyChanged(const SetObjectProperty * change) override;
	void heroMoved(const TryMoveHero & move, bool verbose) override;
	void artifactPut(const ArtifactLocation & place) override;

private:
	/// The command was legal for the bridge, but the game's own callback sent nothing for it.
	struct NotSent : bridge::Refusal
	{
		using bridge::Refusal::Refusal;
	};

	struct Limits
	{
		int decisionSeconds = 600;
		int commandsPerTurn = 512;
		int refusalsInARow = 10;
		int timeoutsInARow = 3;
		bool abortWhenLost = true;
	};

	std::shared_ptr<CCallback> cb;
	Limits limits;
	std::unique_ptr<bridge::Observation> observation;
	bridge::Channel channel;
	std::thread worker;

	// Shared between the network thread and the worker, guarded by `mail`.
	std::mutex mail;
	std::condition_variable changed;
	JsonVector events;
	std::vector<bridge::Question> questions;
	std::set<ObjectInstanceID> removedRivals;
	std::set<int> inFlight;
	/// Answers of the server that overtook the notice of the request they belong to.
	std::map<int, bool> early;
	bool sending = false, refused = false, sentAny = false;
	bool isPlaying = false, newTurn = false, inMovement = false, inCombat = false, foughtNow = false, needsBarrier = false;
	bool stopping = false, over = false;
	std::optional<int3> expectedExit;

	// Network thread only.
	ObjectInstanceID movingHero = ObjectInstanceID::NONE;

	// Worker only.
	JsonNode lastSnapshot;
	int decision = 0, snapshotDay = -1, commandsThisTurn = 0, refusalsInARow = 0, timeoutsInARow = 0;
	bool lost = false;

	void note(const std::string & what, JsonNode details = {});
	void pose(bridge::Question question);
	void consume(int request, bool accepted);

	void submit(const std::function<void(CCallback &)> & send) override;
	void inspect(const std::function<void(CCallback &)> & read) override;
	bool questionOpen() override;
	bool fought() override;
	bool playing() override;
	void expectExit(std::optional<int3> exit) override;

	void run();
	void settle();
	/// Waits for the next decision; false when the game is over for this seat.
	bool awaitDecision();
	std::optional<bridge::Question> openQuestion();
	void greet();
	void decide();
	void announce(const std::optional<bridge::Question> & question);
	/// Handles one line of the controller. True when it used up the decision.
	bool handle(const std::string & line, const std::optional<bridge::Question> & question);
	bool execute(const JsonNode & request, int64_t id, const std::optional<bridge::Question> & question);
	void answer(const bridge::Question & question, int choice);
	/// What the bridge does when the controller does not: the default answer, or the end of the turn.
	void fallBack(const std::optional<bridge::Question> & question, const std::string & why);
	void controllerLost(const std::string & why);
	void say(const std::string & kind, JsonNode message);
};
