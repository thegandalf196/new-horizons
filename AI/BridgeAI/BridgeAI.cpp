/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BridgeAI.h"
#include "ArmyView.h"
#include "BridgeAsks.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/CThreadHelper.h"
#include "../../lib/ScopeGuard.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/json/JsonFormatException.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/ArtifactLocation.h"
#include "../../lib/networkPacks/Component.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include <csignal>

using bridge::number;

namespace
{
/// requestSent arrives on the thread that submits. The battle controller shares the callback, and
/// its requests must not be taken for this seat's adventure requests.
thread_local BridgeAI * submittingBridge = nullptr;

int setting(const char * name, int fallback, int low, int high)
{
	const char * value = std::getenv(name);
	return value ? std::clamp(std::atoi(value), low, high) : fallback;
}

/// Events are kept while other players move; a long wait must not grow without end.
constexpr size_t maximumEvents = 400;
}

BridgeAI::~BridgeAI()
{
	BridgeAI::finish();
}

void BridgeAI::initGameInterface(std::shared_ptr<Environment> environment, std::shared_ptr<CCallback> callback)
{
	env = std::move(environment);
	cb = std::move(callback);
	cbc = cb;
	playerID = *cb->getPlayerID();
	observation = std::make_unique<bridge::Observation>(*cb);
	limits.decisionSeconds = setting("NH_BRIDGE_DECISION_SECONDS", limits.decisionSeconds, 1, 86400);
	limits.commandsPerTurn = setting("NH_BRIDGE_TURN_COMMANDS", limits.commandsPerTurn, 1, 100000);
	const char * whenLost = std::getenv("NH_BRIDGE_ON_LOST");
	limits.abortWhenLost = !whenLost || std::string(whenLost) != "end_turn";
	const char * folder = std::getenv("NH_BRIDGE_DIR");
	const auto problem = folder ? channel.open(folder, "game.sock") : std::string("NH_BRIDGE_DIR is not set");
	logAi->info("%s player %s: %s", MARKER, playerID.toString(), problem.empty() ? "connected" : problem);
	worker = std::thread([this]
	{
		setThreadName("BridgeAI");
		run();
	});
}

void BridgeAI::finish()
{
	{
		std::lock_guard lock(mail);
		stopping = true;
	}
	changed.notify_all();
	channel.wake();
	if(worker.joinable())
		worker.join();
}

// ---- Network thread: record and return -------------------------------------------------------

void BridgeAI::note(const std::string & what, JsonNode details)
{
	details["event"] = JsonNode(what);
	std::lock_guard lock(mail);
	if(events.size() < maximumEvents)
		events.push_back(std::move(details));
}

void BridgeAI::pose(bridge::Question question)
{
	if(question.query == QueryID::NONE)
		return;
	{
		std::lock_guard lock(mail);
		questions.push_back(std::move(question));
	}
	changed.notify_all();
	channel.wake();
}

void BridgeAI::yourTurn(QueryID id)
{
	{
		std::lock_guard lock(mail);
		isPlaying = newTurn = true;
	}
	changed.notify_all();
	channel.wake();
	pose(bridge::plainQuestion(id, "turn_start"));
	for(const auto * hero : cb->getHeroesInfo())
		heroChoices.ask(*this, *hero);
}

void BridgeAI::heroChoicePending(const CGHeroInstance * hero)
{
	heroChoices.ask(*this, *hero);
}

void BridgeAI::playerEndsTurn(PlayerColor player)
{
	if(player != playerID)
		return;
	{
		std::lock_guard lock(mail);
		isPlaying = false;
	}
	changed.notify_all();
	channel.wake();
}

void BridgeAI::gameOver(PlayerColor player, const EVictoryLossCheckResult & result)
{
	JsonNode details;
	details["player"] = JsonNode(bridge::colour(player));
	details["result"] = JsonNode(result.victory() ? "victory" : "defeat");
	note("player_finished", std::move(details));
	if(player != playerID)
		return;
	{
		std::lock_guard lock(mail);
		over = true;
	}
	changed.notify_all();
	channel.wake();
}

void BridgeAI::consume(int request, bool accepted)
{
	inFlight.erase(request);
	refused = refused || !accepted;
}

void BridgeAI::requestSent(const CPackForServer *, int request)
{
	if(submittingBridge != this)
		return;
	std::lock_guard lock(mail);
	sentAny = true;
	inFlight.insert(request);
	if(const auto answer = early.extract(request))
		consume(request, answer.mapped());
}

void BridgeAI::requestRealized(PackageApplied * receipt)
{
	if(receipt->player != playerID)
		return;
	const int request = static_cast<int>(receipt->requestID);
	std::vector<bool> foreign;
	{
		std::lock_guard lock(mail);
		if(inFlight.contains(request))
			consume(request, receipt->result);
		else if(sending)
			early[request] = receipt->result;
		else
			foreign.push_back(receipt->result);
		if(!sending)
			for(const auto & [id, accepted] : std::exchange(early, {}))
				foreign.push_back(accepted);
	}
	// Not an adventure request: the battle controller sent it through the shared callback.
	if(battleAI && std::ranges::find(foreign, false) != foreign.end())
		battleAI->battleRequestRejected();
	changed.notify_all();
}

void BridgeAI::playerBlocked(int reason, bool start)
{
	{
		std::lock_guard lock(mail);
		if(reason == PlayerBlocked::ONGOING_MOVEMENT)
			inMovement = start;
		if(reason == PlayerBlocked::UPCOMING_BATTLE && start)
			inCombat = foughtNow = true;
	}
	changed.notify_all();
}

void BridgeAI::battleStart(const BattleID & battle, const CCreatureSet * army1, const CCreatureSet * army2, int3 pos,
	const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed)
{
	{
		std::lock_guard lock(mail);
		inCombat = foughtNow = true;
	}
	const bool attacking = side == BattleSide::ATTACKER;
	const auto * mine = attacking ? hero1 : hero2;
	const auto * theirs = attacking ? hero2 : hero1;
	JsonNode details;
	details["attacking"] = JsonNode(attacking);
	details["pos"] = bridge::tile(pos);
	if(mine)
		details["hero"] = number(mine->id);
	details["own_army"] = bridge::armyView(attacking ? *army1 : *army2, nullptr);
	// The battlefield shows both armies in full.
	details["their_army"] = bridge::armyView(attacking ? *army2 : *army1, nullptr);
	if(theirs)
	{
		details["their_hero"] = number(theirs->id);
		details["their_owner"] = JsonNode(bridge::colour(theirs->getOwner()));
	}
	note("battle_started", std::move(details));
	CAdventureAI::battleStart(battle, army1, army2, pos, hero1, hero2, side, replayAllowed);
}

void BridgeAI::battleEnd(const BattleID & battle, const BattleResult * result, QueryID id)
{
	const auto side = cbc->getBattle(battle)->battleGetMySide();
	JsonNode details;
	details["won"] = JsonNode(result->winner == side);
	static constexpr std::array endings{"fought_out", "escaped", "surrendered"};
	const auto ending = static_cast<size_t>(result->result);
	details["ending"] = JsonNode(ending < endings.size() ? endings[ending] : "other");
	if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
	{
		const auto other = side == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
		for(const auto & [name, who] : {std::pair("own_losses", side), std::pair("their_losses", other)})
		{
			details[name].setType(JsonNode::JsonType::DATA_STRUCT);
			for(const auto & [creature, count] : result->casualties[who])
				details[name][bridge::shortKey(CreatureID::encode(creature.getNum()))] = number(int64_t{count});
		}
		details["experience"] = number(static_cast<int64_t>(result->exp[side]));
	}
	note("battle_ended", std::move(details));
	CAdventureAI::battleEnd(battle, result, id);
	if(id != QueryID::NONE && cb->getPlayerState(playerID)->isHuman())
		pose(bridge::plainQuestion(id, "battle_result"));
}

void BridgeAI::battleEnded()
{
	{
		std::lock_guard lock(mail);
		inCombat = false;
		// Level-ups and rewards of the battle follow in the same server step.
		needsBarrier = true;
	}
	changed.notify_all();
}

void BridgeAI::heroGotLevel(const CGHeroInstance * hero, PrimarySkill gained, std::vector<SecondarySkill> & skills,
	const std::vector<newHorizonsHeroes::PerkOfferCandidate> & perks, QueryID id)
{
	pose(hero ? bridge::levelQuestion(*hero, gained, skills, perks, id) : bridge::plainQuestion(id, "level_up"));
}

void BridgeAI::heroGotFourOfferLevel(const CGHeroInstance * hero, PrimarySkill gained,
	const newHorizonsHeroes::FourOfferProgressionOffer & offer, QueryID id, bool, QueryID replaces, int)
{
	if(replaces != QueryID::NONE)
	{
		std::lock_guard lock(mail);
		std::erase_if(questions, [replaces](const auto & question) { return question.query == replaces; });
	}
	pose(hero ? bridge::fourOfferQuestion(*cb, *hero, gained, offer, id) : bridge::plainQuestion(id, "level_up"));
}

void BridgeAI::heroGotMastery(const newHorizonsHeroes::MasteryOffer & offer, QueryID id)
{
	pose(bridge::masteryQuestion(offer, id));
}

void BridgeAI::heroGotCommandEnhancement(const newHorizonsHeroes::CommandEnhancementOffer & offer, QueryID id)
{
	if(offer.player == playerID)
		pose(bridge::enhancementQuestion(offer, id));
}

void BridgeAI::heroGotChampionClass(const CGHeroInstance * hero, QueryID id)
{
	pose(bridge::championClassQuestion(*hero, id));
}

void BridgeAI::commanderGotLevel(const CCommanderInstance *, std::vector<ui32>, QueryID id)
{
	pose(bridge::plainQuestion(id, "commander_level"));
}

void BridgeAI::showBlockingDialog(const std::string & text, const std::vector<Component> & items, QueryID id, int,
	bool selection, bool cancel, bool)
{
	const auto heroes = cb->getHeroesInfo();
	const auto moving = std::ranges::find(heroes, movingHero, &CGHeroInstance::id);
	const auto * visitor = moving == heroes.end() ? nullptr : *moving;
	pose(bridge::dialogQuestion(text, items, id, selection, cancel, visitor));
}

void BridgeAI::showGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down, bool removable, QueryID id, const MetaString & title)
{
	auto question = bridge::windowQuestion(id, "garrison", {"army_move", "army_split", "army_merge", "army_swap", "army_dismiss"});
	question.view["removable"] = JsonNode(removable);
	question.view["title"] = JsonNode(bridge::text(title));
	if(up)
	{
		question.view["garrison"] = number(up->id);
		question.view["garrison_army"] = bridge::armyView(*up, nullptr);
	}
	if(down)
		question.view["hero"] = number(down->id);
	pose(std::move(question));
}

void BridgeAI::showTeleportDialog(const CGHeroInstance *, TeleportChannelID, TTeleportExitsList exits, bool impassable, QueryID id)
{
	auto question = bridge::teleportQuestion(exits, impassable, id);
	{
		std::lock_guard lock(mail);
		if(!impassable && expectedExit)
			for(size_t index = 0; index < exits.size(); ++index)
				if(exits[index].second == *expectedExit)
				{
					// The walk in progress goes through this exit; it is answered without asking.
					question.fallback = static_cast<int>(index);
					question.automatic = true;
				}
	}
	pose(std::move(question));
}

void BridgeAI::showMapObjectSelectDialog(QueryID id, const Component &, const MetaString & title, const MetaString & description,
	const std::vector<ObjectInstanceID> & objects)
{
	pose(bridge::objectQuestion(*cb, id, title, description, objects));
}

void BridgeAI::heroExchangeStarted(ObjectInstanceID left, ObjectInstanceID right, QueryID id)
{
	auto question = bridge::windowQuestion(id, "meeting", {"army_move", "army_split", "army_merge", "army_swap", "army_dismiss", "artifact_move"});
	question.view["heroes"].Vector() = {number(left), number(right)};
	pose(std::move(question));
}

void BridgeAI::showRecruitmentDialog(const CGDwelling * dwelling, const CArmedInstance * army, int, QueryID id)
{
	auto question = bridge::windowQuestion(id, "recruitment", {"recruit", "army_merge", "army_swap", "army_split", "army_dismiss", "muster"});
	if(dwelling)
	{
		question.view["from"] = number(dwelling->id);
		question.view["stock"] = bridge::dwellingStock(*cb, *dwelling);
	}
	if(army)
		question.view["to"] = number(army->id);
	pose(std::move(question));
}

void BridgeAI::showTavernWindow(const CGObjectInstance * object, const CGHeroInstance *, QueryID id)
{
	auto question = bridge::windowQuestion(id, "tavern", {"hire"});
	if(object)
		question.view["tavern"] = number(object->id);
	pose(std::move(question));
}

void BridgeAI::showUniversityWindow(const IMarket *, const CGHeroInstance *, QueryID id)
{
	pose(bridge::windowQuestion(id, "university", {}));
}

void BridgeAI::showMarketWindow(const IMarket *, const CGHeroInstance *, QueryID id)
{
	pose(bridge::windowQuestion(id, "market", {"trade"}));
}

std::optional<BattleAction> BridgeAI::makeSurrenderRetreatDecision(const BattleID &, const BattleStateInfoForRetreat &)
{
	return std::nullopt;
}

void BridgeAI::showInfoDialog(EInfoWindowMode, const std::string & text, const std::vector<Component> & items, int)
{
	JsonNode details;
	details["text"] = JsonNode(text);
	if(!items.empty())
		details["items"] = bridge::components(items);
	note("message", std::move(details));
}

void BridgeAI::objectRemoved(const CGObjectInstance * object, const PlayerColor & initiator)
{
	// Computer seats are also told about rival heroes they cannot see; a person would not be.
	if(!object || !cb->isVisible(object) || object->ID == Obj::EVENT)
		return;
	const auto * hero = dynamic_cast<const CGHeroInstance *>(object);
	if(hero && hero->getOwner() != playerID && hero->isGarrisoned())
		return;
	JsonNode details;
	details["object"] = number(object->id);
	details["name"] = JsonNode(bridge::objectName(*object));
	details["pos"] = bridge::tile(object->visitablePos());
	if(initiator.isValidPlayer())
		details["by"] = JsonNode(initiator == playerID ? "me" : bridge::colour(initiator));
	if(hero)
	{
		details["owner"] = JsonNode(hero->getOwner() == playerID ? "me" : bridge::colour(hero->getOwner()));
		std::lock_guard lock(mail);
		removedRivals.insert(object->id);
	}
	note("removed", std::move(details));
}

void BridgeAI::objectPropertyChanged(const SetObjectProperty * change)
{
	if(change->what != ObjProperty::OWNER)
		return;
	const auto * object = cb->getObj(change->id, false);
	if(!object || !cb->isVisible(object))
		return;
	JsonNode details;
	details["object"] = number(object->id);
	details["name"] = JsonNode(bridge::objectName(*object));
	details["pos"] = bridge::tile(object->visitablePos());
	details["owner"] = JsonNode(object->getOwner() == playerID ? "me" : bridge::colour(object->getOwner()));
	note("owner_changed", std::move(details));
}

void BridgeAI::heroMoved(const TryMoveHero & move, bool)
{
	const auto * hero = cb->getHero(move.id);
	if(!hero)
		return;
	if(hero->getOwner() == playerID)
	{
		movingHero = move.id;
		return;
	}
	const auto from = hero->convertToVisitablePos(move.start), to = hero->convertToVisitablePos(move.end);
	if(from == to || !cb->isVisible(to))
		return;
	std::lock_guard lock(mail);
	if(!events.empty() && events.back()["event"].String() == "rival_moved" && events.back()["object"].Integer() == move.id.getNum())
	{
		events.back()["to"] = bridge::tile(to); // One line per march, not per step.
		return;
	}
	if(events.size() >= maximumEvents)
		return;
	JsonNode details;
	details["event"] = JsonNode("rival_moved");
	details["object"] = number(move.id);
	details["owner"] = JsonNode(bridge::colour(hero->getOwner()));
	if(cb->isVisible(from))
		details["from"] = bridge::tile(from);
	details["to"] = bridge::tile(to);
	events.push_back(std::move(details));
}

void BridgeAI::artifactPut(const ArtifactLocation & place)
{
	JsonNode details;
	details["hero"] = number(place.artHolder);
	details["slot"] = number(int64_t{place.slot.getNum()});
	note("artifact_received", std::move(details));
}

// ---- Worker thread ---------------------------------------------------------------------------

void BridgeAI::settle()
{
	while(true)
	{
		{
			std::unique_lock lock(mail);
			changed.wait(lock, [this]
			{
				return stopping || over || (inFlight.empty() && (!questions.empty() || (!inMovement && !inCombat)));
			});
			if(stopping || over)
				return;
			if(!questions.empty() && questions.back().automatic)
			{
				const auto question = questions.back();
				questions.pop_back();
				lock.unlock();
				answer(question, question.fallback);
				continue;
			}
			if(!needsBarrier || inCombat)
				return;
			needsBarrier = false;
			sending = true;
		}
		// The server answers requests in order and never refuses this one, so its answer proves that
		// everything the battle caused has arrived. The stored value is interface-local and unused here.
		{
			std::shared_lock state(CGameState::mutex);
			submittingBridge = this;
			const auto reset = vstd::makeScopeGuard([] { submittingBridge = nullptr; });
			JsonNode nothing;
			nothing.setType(JsonNode::JsonType::DATA_STRUCT);
			cb->saveLocalState(nothing);
		}
		std::lock_guard lock(mail);
		sending = false;
	}
}

void BridgeAI::submit(const std::function<void(CCallback &)> & send)
{
	{
		std::lock_guard lock(mail);
		if(stopping || over)
			throw bridge::Refusal("the game is over");
		sending = true;
		refused = sentAny = foughtNow = false;
	}
	{
		std::shared_lock state(CGameState::mutex);
		submittingBridge = this;
		const auto reset = vstd::makeScopeGuard([this]
		{
			submittingBridge = nullptr;
			std::lock_guard lock(mail);
			sending = false;
		});
		send(*cb);
	}
	{
		std::lock_guard lock(mail);
		if(!sentAny)
			throw NotSent("the game sent no request for this command");
	}
	// Remember refusals before settle(): its own barrier and automatic answers are separate requests.
	{
		std::unique_lock lock(mail);
		changed.wait(lock, [this] { return stopping || inFlight.empty(); });
		if(refused)
			throw bridge::ServerRefusal("the server refused the request");
	}
	settle();
}

void BridgeAI::inspect(const std::function<void(CCallback &)> & read)
{
	std::shared_lock state(CGameState::mutex);
	read(*cb);
}

bool BridgeAI::questionOpen()
{
	std::lock_guard lock(mail);
	return !questions.empty();
}

bool BridgeAI::fought()
{
	std::lock_guard lock(mail);
	return foughtNow;
}

bool BridgeAI::playing()
{
	std::lock_guard lock(mail);
	return isPlaying && !stopping && !over;
}

void BridgeAI::expectExit(std::optional<int3> exit)
{
	std::lock_guard lock(mail);
	expectedExit = exit;
}

std::optional<bridge::Question> BridgeAI::openQuestion()
{
	std::lock_guard lock(mail);
	return questions.empty() ? std::nullopt : std::optional(questions.back());
}

bool BridgeAI::awaitDecision()
{
	while(true)
	{
		{
			std::unique_lock lock(mail);
			changed.wait(lock, [this] { return stopping || over || !questions.empty() || (isPlaying && inFlight.empty()); });
			if(stopping || over)
				return false;
		}
		settle();
		const auto question = openQuestion();
		if(question && question->view["kind"].String() == "turn_start")
		{
			// Part of the turn protocol, nothing to decide.
			answer(*question, 0);
			continue;
		}
		std::lock_guard lock(mail);
		if(stopping || over)
			return false;
		if(std::exchange(newTurn, false))
			commandsThisTurn = refusalsInARow = 0;
		if(question || (isPlaying && !inCombat && !inMovement))
			return true;
	}
}

void BridgeAI::say(const std::string & kind, JsonNode message)
{
	message["type"] = JsonNode(kind);
	if(!lost && !channel.send(bridge::oneLine(message)))
		controllerLost("the controller closed the connection");
}

void BridgeAI::run()
{
	try
	{
		greet();
		while(awaitDecision())
			decide();
	}
	catch(const std::exception & error)
	{
		logAi->error("%s player %s: stopped by an error: %s", MARKER, playerID.toString(), error.what());
		JsonNode message;
		message["reason"] = JsonNode(error.what());
		say("broken", std::move(message));
		// Nobody is left to end this seat's turns, so the game cannot go on.
		limits.abortWhenLost = true;
		controllerLost("internal error");
		return;
	}
	JsonNode message;
	{
		std::lock_guard lock(mail);
		message["finished"] = JsonNode(over);
		message["events"].setType(JsonNode::JsonType::DATA_VECTOR);
		message["events"].Vector() = std::exchange(events, {});
	}
	if(channel.connected())
		say("game_over", std::move(message));
	channel.close();
}

void BridgeAI::greet()
{
	JsonNode message;
	message["protocol"] = number(int64_t{PROTOCOL});
	message["seat"] = JsonNode(playerID.toString());
	inspect([&](CCallback & callback) { message["options"] = bridge::Observation::options(callback); });
	message["commands"].setType(JsonNode::JsonType::DATA_VECTOR);
	for(const auto & name : bridge::commandNames())
		message["commands"].Vector().emplace_back(name);
	for(const auto & name : bridge::askNames())
		message["asks"].Vector().emplace_back(name);
	message["limits"]["decision_seconds"] = number(int64_t{limits.decisionSeconds});
	message["limits"]["commands_per_turn"] = number(int64_t{limits.commandsPerTurn});
	message["limits"]["refusals_in_a_row"] = number(int64_t{limits.refusalsInARow});
	if(!channel.connected())
		controllerLost("no controller");
	else
		say("hello", std::move(message));
}

void BridgeAI::announce(const std::optional<bridge::Question> & question)
{
	JsonNode message, snapshot;
	std::set<ObjectInstanceID> removed;
	{
		std::lock_guard lock(mail);
		message["events"].setType(JsonNode::JsonType::DATA_VECTOR);
		message["events"].Vector() = std::exchange(events, {});
		removed = std::exchange(removedRivals, {});
	}
	inspect([&](CCallback &)
	{
		for(const auto id : removed)
			observation->forget(id);
		snapshot = observation->snapshot();
	});
	const auto compact = bridge::oneLine(snapshot);
	const int day = static_cast<int>(snapshot["player"]["day"].Integer());
	message["id"] = number(int64_t{++decision});
	message["kind"] = JsonNode(question ? "question" : "turn");
	message["day"] = number(int64_t{day});
	message["hash"] = JsonNode(bridge::fingerprint(compact));
	if(question)
	{
		message["question"] = question->view;
		message["question"]["default"] = number(int64_t{question->fallback});
	}
	if(day != snapshotDay && !question)
	{
		message["observation"] = snapshot;
		snapshotDay = day;
	}
	else if(auto patch = bridge::mergePatch(lastSnapshot, snapshot))
		message["delta"] = std::move(*patch);
	lastSnapshot = std::move(snapshot);
	say("decision", std::move(message));
}

void BridgeAI::decide()
{
	const auto question = openQuestion();
	if(!lost)
		announce(question);
	if(lost)
	{
		fallBack(question, "no controller");
		return;
	}
	if(!question && commandsThisTurn >= limits.commandsPerTurn)
	{
		fallBack(question, "too many commands in one turn");
		return;
	}
	const auto deadline = bridge::Channel::Clock::now() + std::chrono::seconds(limits.decisionSeconds);
	while(!lost)
	{
		if(refusalsInARow >= limits.refusalsInARow)
		{
			refusalsInARow = 0;
			fallBack(question, "too many refused commands in a row");
			return;
		}
		std::string line;
		switch(channel.receive(line, deadline))
		{
		case bridge::Channel::Outcome::LINE:
			timeoutsInARow = 0;
			if(handle(line, question))
				return;
			break;
		case bridge::Channel::Outcome::OVERSIZED:
		{
			JsonNode message;
			message["ok"] = JsonNode(false);
			message["stage"] = JsonNode("bridge");
			message["reason"] = JsonNode("the line is too long");
			++refusalsInARow;
			say("result", std::move(message));
			break;
		}
		case bridge::Channel::Outcome::WOKEN:
		{
			{
				std::lock_guard lock(mail);
				if(stopping || over)
					return;
			}
			// A question that arrived after this decision was announced replaces it.
			const auto current = openQuestion();
			if(current.has_value() != question.has_value() || (current && current->query != question->query) || (!question && !playing()))
				return;
			break;
		}
		case bridge::Channel::Outcome::TIMEOUT:
			if(++timeoutsInARow >= limits.timeoutsInARow)
				controllerLost("no decision in time, " + std::to_string(timeoutsInARow) + " times in a row");
			fallBack(question, "no decision in time");
			return;
		case bridge::Channel::Outcome::CLOSED:
			controllerLost("the controller closed the connection");
			break;
		}
	}
	fallBack(question, "no controller");
}

bool BridgeAI::handle(const std::string & line, const std::optional<bridge::Question> & question)
{
	JsonNode message;
	message["ok"] = JsonNode(true);
	bool isCommand = true;
	try
	{
		JsonParsingSettings rules;
		rules.mode = JsonParsingSettings::JsonFormatMode::JSON;
		rules.maxDepth = 8;
		rules.strict = true;
		JsonNode request;
		try
		{
			request = JsonNode(line.data(), line.size(), rules, "bridge controller");
		}
		catch(const std::exception &)
		{
			throw bridge::Refusal("not a valid JSON line");
		}
		if(!request.isStruct())
			throw bridge::Refusal("a request is one JSON object");
		const auto & id = request.Struct()["id"];
		if(id.getType() != JsonNode::JsonType::DATA_INTEGER)
			throw bridge::Refusal("missing field 'id': the number of the decision this answers");
		message["id"] = id;
		if(id.Integer() != decision)
			throw bridge::Refusal("decision " + std::to_string(id.Integer()) + " is not open; the open one is " + std::to_string(decision));
		const bool asks = request.Struct().contains("ask");
		if(asks == request.Struct().contains("cmd"))
			throw bridge::Refusal("give exactly one of 'cmd' and 'ask'");
		const auto & name = request[asks ? "ask" : "cmd"];
		if(!name.isString())
			throw bridge::Refusal("'cmd' and 'ask' name a command or question");
		if(!asks)
			return execute(request, id.Integer(), question);
		isCommand = false;
		message["ask"] = name;
		bridge::Fields fields(request, {"id", "ask"});
		inspect([&](CCallback & callback) { message["answer"] = bridge::answerAsk(name.String(), fields, callback); });
	}
	catch(const bridge::Refusal & refusal)
	{
		message["ok"] = JsonNode(false);
		message["stage"] = JsonNode("bridge");
		message["reason"] = JsonNode(refusal.what());
		if(isCommand)
			++refusalsInARow;
	}
	say(isCommand ? "result" : "answer", std::move(message));
	return false;
}

bool BridgeAI::execute(const JsonNode & request, int64_t id, const std::optional<bridge::Question> & question)
{
	const auto & name = request["cmd"].String();
	JsonNode message;
	message["id"] = number(id);
	message["cmd"] = JsonNode(name);
	bool used = true;
	try
	{
		bridge::Fields fields(request, {"id", "cmd"});
		if(name == "answer")
		{
			const int query = fields.integer("query", 0, std::numeric_limits<int>::max());
			const int choice = fields.integer("choice", -1, std::numeric_limits<int>::max());
			fields.done();
			if(!question || question->query.getNum() != query)
				throw bridge::Refusal("question " + std::to_string(query) + " is not open");
			if(!question->legal.empty() && !question->legal.contains(choice))
				throw bridge::Refusal("choice " + std::to_string(choice) + " is not among the offered replies");
			answer(*question, choice);
		}
		else
		{
			if(question && !question->commands.contains(name))
				throw bridge::Refusal("answer question " + std::to_string(question->query.getNum()) + " first");
			++commandsThisTurn;
			if(auto told = bridge::runCommand(name, fields, *this); !told.isNull())
				message["done"] = std::move(told);
		}
		message["ok"] = JsonNode(true);
		refusalsInARow = 0;
	}
	catch(const NotSent & problem)
	{
		message["ok"] = JsonNode(false);
		message["stage"] = JsonNode("not_sent");
		message["reason"] = JsonNode(problem.what());
		used = false;
	}
	catch(const bridge::Refusal & refusal)
	{
		message["ok"] = JsonNode(false);
		message["stage"] = JsonNode("bridge");
		message["reason"] = JsonNode(refusal.what());
		used = false;
	}
	catch(const bridge::ServerRefusal & refusal)
	{
		message["ok"] = JsonNode(false);
		message["stage"] = JsonNode("server");
		message["reason"] = JsonNode(refusal.what());
		settle();
	}
	if(!message["ok"].Bool())
		++refusalsInARow;
	message["next"] = JsonNode(used ? "new_decision" : "same_decision");
	say("result", std::move(message));
	return used;
}

void BridgeAI::answer(const bridge::Question & question, int choice)
{
	{
		std::lock_guard lock(mail);
		std::erase_if(questions, [&](const auto & open) { return open.query == question.query; });
	}
	try
	{
		submit([&](CCallback & callback) { bridge::sendAnswer(callback, question, choice); });
	}
	catch(const bridge::ServerRefusal &)
	{
		// The question is still open on the server, so it must stay open here.
		std::lock_guard lock(mail);
		questions.push_back(question);
		throw;
	}
}

void BridgeAI::fallBack(const std::optional<bridge::Question> & question, const std::string & why)
{
	JsonNode details;
	details["reason"] = JsonNode(why);
	details["did"] = JsonNode(question ? "default_answer" : "end_turn");
	note("decided_by_bridge", std::move(details));
	try
	{
		if(question)
			answer(*question, question->fallback);
		else
			bridge::endTurn(*this);
	}
	catch(const std::runtime_error & problem)
	{
		{
			std::lock_guard lock(mail);
			if(stopping || over)
				return;
		}
		if(question || !questionOpen())
		{
			// Neither the default answer nor the end of the turn is possible: the match cannot go on.
			logAi->error("%s player %s: cannot continue: %s", MARKER, playerID.toString(), problem.what());
			limits.abortWhenLost = true;
			controllerLost(problem.what());
			std::unique_lock lock(mail);
			changed.wait(lock, [this] { return stopping; });
		}
	}
}

void BridgeAI::controllerLost(const std::string & why)
{
	lost = true;
	channel.close();
	{
		std::lock_guard lock(mail);
		if(stopping)
			return;
	}
	logAi->warn("%s player %s: controller lost (%s); %s", MARKER, playerID.toString(), why,
		limits.abortWhenLost ? "stopping the game" : "the seat ends its turns");
	if(limits.abortWhenLost)
		std::raise(SIGTERM);
}
