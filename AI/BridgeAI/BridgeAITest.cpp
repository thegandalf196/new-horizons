/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "BridgeAI.h"
#include "../../test/mock/TinyMapGameTest.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/callback/IClient.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/Component.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include <fcntl.h>
#include <filesystem>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace
{
const PlayerColor seat(0), rival(1);

/// Stands in for the client and the server. It answers every request at once, before the client
/// even reports it as sent, which is the hardest order the real client can produce.
class InstantAuthority final : public IClient
{
	std::mutex guard;
	std::vector<std::unique_ptr<CPackForServer>> requests;
public:
	BridgeAI * controller = nullptr;
	std::atomic<bool> accepts = true;

	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor, const BattleID &, const BattleStateInfoForRetreat &) override { return {}; }
	int sendRequest(const CPackForServer & request, PlayerColor player, bool) override
	{
		int id = 0;
		{
			std::lock_guard lock(guard);
			requests.push_back(CMemorySerializer::deepCopy(request));
			id = static_cast<int>(requests.size());
		}
		PackageApplied receipt(player, static_cast<uint32_t>(id), 0, accepts.load());
		controller->requestRealized(&receipt);
		controller->requestSent(&request, id);
		if(accepts && dynamic_cast<const EndTurn *>(&request))
			controller->playerEndsTurn(player);
		return id;
	}

	template<typename Pack> int count()
	{
		std::lock_guard lock(guard);
		return static_cast<int>(std::ranges::count_if(requests, [](const auto & pack) { return dynamic_cast<const Pack *>(pack.get()); }));
	}

	std::optional<int32_t> lastReply()
	{
		std::lock_guard lock(guard);
		for(const auto & pack : std::views::reverse(requests))
			if(const auto * reply = dynamic_cast<const QueryReply *>(pack.get()))
				return reply->reply;
		return {};
	}
};

/// The other end of the socket.
class Controller
{
	int listener = -1, stream = -1;
	std::string buffer;
public:
	std::filesystem::path folder;
	/// Everything the bridge ever said, to search for leaks.
	std::string heard;

	Controller()
	{
		std::string pattern = (std::filesystem::temp_directory_path() / "nh-bridge-XXXXXX").string();
		folder = ::mkdtemp(pattern.data());
		sockaddr_un address{};
		address.sun_family = AF_UNIX;
		// A socket address holds about 107 characters, so bind relative to the folder.
		const int handle = ::open(folder.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC);
		const auto path = "/proc/self/fd/" + std::to_string(handle) + "/game.sock";
		std::memcpy(address.sun_path, path.c_str(), std::min(path.size() + 1, sizeof(address.sun_path) - 1));
		listener = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
		const bool bound = ::bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == 0;
		::close(handle);
		if(!bound || ::listen(listener, 1))
			throw std::runtime_error("cannot listen in " + folder.string());
	}

	~Controller()
	{
		hangUp();
		::close(listener);
		std::filesystem::remove_all(folder);
	}

	void accept() { stream = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC); }
	void hangUp()
	{
		if(stream >= 0)
			::close(stream);
		stream = -1;
	}

	void say(const std::string & line)
	{
		const auto bytes = line + '\n';
		for(size_t sent = 0; sent < bytes.size();)
		{
			const auto count = ::send(stream, bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
			ASSERT_GT(count, 0);
			sent += static_cast<size_t>(count);
		}
	}

	/// The next message, or null after ten seconds of silence.
	JsonNode hear()
	{
		while(buffer.find('\n') == std::string::npos)
		{
			pollfd ready{stream, POLLIN, 0};
			std::array<char, 65536> chunk{};
			if(::poll(&ready, 1, 10000) <= 0)
				return {};
			const auto count = ::recv(stream, chunk.data(), chunk.size(), 0);
			if(count <= 0)
				return {};
			buffer.append(chunk.data(), static_cast<size_t>(count));
		}
		const auto line = buffer.substr(0, buffer.find('\n'));
		buffer.erase(0, line.size() + 1);
		heard += line + '\n';
		return JsonNode(line.data(), line.size(), "bridge");
	}

	JsonNode ask(const std::string & line)
	{
		say(line);
		return hear();
	}
};

class BridgeSeat : public TinyMapGameTest
{
protected:
	std::unique_ptr<Controller> controller = std::make_unique<Controller>();
	InstantAuthority authority;
	std::shared_ptr<CCallback> callback;
	std::shared_ptr<BridgeAI> bridgeSeat;
	int64_t decision = 0;

	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		for(const char * name : {"NH_BRIDGE_DECISION_SECONDS", "NH_BRIDGE_TURN_COMMANDS"})
			::unsetenv(name);
		::setenv("NH_BRIDGE_DIR", controller->folder.c_str(), 1);
		// The other policy ends the process, which is no help to a test.
		::setenv("NH_BRIDGE_ON_LOST", "end_turn", 1);
	}

	void TearDown() override
	{
		if(bridgeSeat)
			bridgeSeat->finish();
		bridgeSeat.reset();
		TinyMapGameTest::TearDown();
	}

	void start()
	{
		TinyH3M::TinyH3MBuilder map(EMapFormat::SOD);
		map.size(36).playerActive(seat).playerActive(rival)
			.hero({5,5,0}, HeroTypeID(0), seat).heroGarrison({{CreatureID::ARCHER, 20}})
			.resource({7,5,0}, GameResID::GOLD, 10)
			.resource({30,10,0}, GameResID::WOOD, 10)
			.hero({30,30,0}, HeroTypeID(1), rival).heroGarrison({{CreatureID::ARCHER, 20}});
		startWithMap(std::move(map));
		callback = makeCallback(seat, &authority);
		bridgeSeat = std::make_shared<BridgeAI>();
		authority.controller = bridgeSeat.get();
		bridgeSeat->initGameInterface(nullptr, callback);
		controller->accept();
		ASSERT_EQ(controller->hear()["type"].String(), "hello");
	}

	JsonNode openTurn()
	{
		bridgeSeat->yourTurn(QueryID(1));
		auto message = controller->hear();
		EXPECT_EQ(message["type"].String(), "decision");
		EXPECT_EQ(message["kind"].String(), "turn");
		decision = message["id"].Integer();
		return message;
	}

	std::string request(const std::string & rest) const { return "{\"id\":" + std::to_string(decision) + "," + rest + "}"; }

	template<typename Condition> static bool eventually(Condition && condition)
	{
		for(int attempt = 0; attempt < 500 && !condition(); ++attempt)
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
		return condition();
	}
};
}

TEST_F(BridgeSeat, hiddenObjectsAppearInNoReply)
{
	start();
	const auto * hidden = expectAt<CGObjectInstance>({30,10,0});
	const auto * enemy = findHeroByOwner(rival);
	const auto * shown = expectAt<CGObjectInstance>({7,5,0});
	ASSERT_TRUE(hidden && enemy && shown);
	ASSERT_FALSE(callback->isVisible(hidden));
	ASSERT_FALSE(callback->isVisible(enemy));
	ASSERT_TRUE(callback->isVisible(shown));
	const auto turn = openTurn();
	const auto & world = turn["observation"];
	const auto name = [](const CGObjectInstance * object) { return std::to_string(object->id.getNum()); };
	EXPECT_TRUE(world["objects"].Struct().contains(name(shown)));
	EXPECT_FALSE(world["objects"].Struct().contains(name(hidden)));
	EXPECT_TRUE(world["enemies"].Struct().empty());
	const auto hero = name(findHeroByOwner(seat));

	// A hidden object is refused in the same words as one that does not exist.
	const auto refusal = [&](const std::string & id) { return controller->ask(request("\"ask\":\"object\",\"object\":" + id))["reason"].String(); };
	EXPECT_EQ(refusal(name(hidden)), "no visible object " + name(hidden));
	EXPECT_EQ(refusal("98765"), "no visible object 98765");
	controller->heard.clear();
	for(const auto & question : {"\"ask\":\"paths\",\"max_days\":28,\"hero\":" + hero, "\"ask\":\"frontier\",\"hero\":" + hero,
		std::string("\"ask\":\"army_fit\",\"from\":" + hero + ",\"to\":" + hero)})
		EXPECT_TRUE(controller->ask(request(question))["ok"].Bool()) << question;
	EXPECT_EQ(controller->heard.find("\"object\":" + name(hidden) + ","), std::string::npos);
	EXPECT_EQ(controller->heard.find("\"object\":" + name(enemy) + ","), std::string::npos);
	const auto drawn = controller->ask(request("\"ask\":\"terrain\",\"from\":[0,0,0]"));
	EXPECT_EQ(drawn["answer"]["rows"][5].String()[7], 'o');
	EXPECT_EQ(drawn["answer"]["rows"][10].String()[30], '?');
	EXPECT_EQ(drawn["answer"]["rows"][30].String()[30], '?');
	EXPECT_FALSE(controller->ask(request("\"ask\":\"path\",\"to\":[30,10,0],\"hero\":" + hero))["ok"].Bool());
	const auto stolen = controller->ask(request("\"ask\":\"hero\",\"hero\":" + name(enemy)));
	EXPECT_EQ(stolen["reason"].String(), "no own hero " + name(enemy));
}

TEST_F(BridgeSeat, malformedAndIllegalRequestsNeverReachTheServer)
{
	start();
	openTurn();
	const auto hero = std::to_string(findHeroByOwner(seat)->id.getNum());
	const auto enemy = std::to_string(findHeroByOwner(rival)->id.getNum());
	const auto refused = [&](const std::string & line)
	{
		const auto reply = controller->ask(line);
		EXPECT_FALSE(reply["ok"].Bool()) << line;
		EXPECT_EQ(reply["stage"].String(), "bridge") << line;
		EXPECT_FALSE(reply["reason"].String().empty()) << line;
	};
	refused("not json");
	refused("[1]");
	refused(R"({"cmd":"end_turn"})");
	refused("{\"id\":" + std::to_string(decision + 5) + ",\"cmd\":\"end_turn\"}");
	refused(request("\"cmd\":\"end_turn\",\"now\":true"));
	refused(request("\"cmd\":\"fly\""));
	refused(request("\"cmd\":\"move\",\"to\":[7,5,0],\"hero\":\"" + hero + "\""));
	refused(request("\"cmd\":\"move\",\"to\":[7,5],\"hero\":" + hero));
	refused(request("\"cmd\":\"move\",\"to\":[7,5,0],\"hero\":" + enemy));
	EXPECT_EQ(authority.count<MoveHero>(), 0);
	EXPECT_EQ(authority.count<EndTurn>(), 0);
	// A legal question does not count as a refusal and does not use up the decision.
	EXPECT_TRUE(controller->ask(request("\"ask\":\"path\",\"to\":[6,5,0],\"hero\":" + hero))["ok"].Bool());
	// The tenth refusal in a row ends the turn.
	refused(std::string(bridge::Channel::maximumLine + 10, 'x'));
	EXPECT_TRUE(eventually([&] { return authority.count<EndTurn>() == 1; }));
}

TEST_F(BridgeSeat, serverRefusalIsReportedAndTheTurnGoesOn)
{
	start();
	openTurn();
	authority.accepts = false;
	const auto reply = controller->ask(request("\"cmd\":\"end_turn\""));
	EXPECT_FALSE(reply["ok"].Bool());
	EXPECT_EQ(reply["stage"].String(), "server");
	const auto next = controller->hear();
	EXPECT_EQ(next["type"].String(), "decision");
	EXPECT_EQ(next["kind"].String(), "turn");
	EXPECT_GT(next["id"].Integer(), decision);
	EXPECT_TRUE(next["observation"].isNull()) << "nothing changed, so the world is not repeated";
	decision = next["id"].Integer();
	authority.accepts = true;
	EXPECT_TRUE(controller->ask(request("\"cmd\":\"end_turn\""))["ok"].Bool());
}

TEST_F(BridgeSeat, aQuestionReplacesTheOpenDecisionAndTakesOnlyOfferedReplies)
{
	start();
	openTurn();
	bridgeSeat->showBlockingDialog("Take it?", {Component(ComponentType::RESOURCE, GameResID(GameResID::GOLD), 500)},
		QueryID(7), 0, false, true, false);
	const auto posed = controller->hear();
	ASSERT_EQ(posed["kind"].String(), "question");
	EXPECT_EQ(posed["question"]["text"].String(), "Take it?");
	EXPECT_EQ(posed["question"]["default"].Integer(), 1);
	const auto stale = controller->ask(request("\"cmd\":\"end_turn\""));
	EXPECT_FALSE(stale["ok"].Bool());
	decision = posed["id"].Integer();
	EXPECT_FALSE(controller->ask(request("\"cmd\":\"end_turn\""))["ok"].Bool());
	EXPECT_FALSE(controller->ask(request("\"cmd\":\"answer\",\"query\":7,\"choice\":2"))["ok"].Bool());
	EXPECT_TRUE(controller->ask(request("\"cmd\":\"answer\",\"query\":7,\"choice\":0"))["ok"].Bool());
	EXPECT_EQ(authority.lastReply(), std::optional<int32_t>(0));
	EXPECT_EQ(controller->hear()["kind"].String(), "turn");
}

TEST_F(BridgeSeat, silenceTakesTheDefaultAndEndsTheTurn)
{
	::setenv("NH_BRIDGE_DECISION_SECONDS", "1", 1);
	start();
	openTurn();
	EXPECT_TRUE(eventually([&] { return authority.count<EndTurn>() == 1; }));
	bridgeSeat->showBlockingDialog("", {}, QueryID(9), 0, false, true, false);
	EXPECT_TRUE(eventually([&] { return authority.lastReply() == std::optional<int32_t>(1); }));
}

TEST_F(BridgeSeat, theCommandLimitCountsEachTurnAnew)
{
	::setenv("NH_BRIDGE_TURN_COMMANDS", "2", 1);
	start();
	// Computer seats of a real game get their turn without a question to answer.
	for(int day = 1; day <= 4; ++day)
	{
		bridgeSeat->yourTurn(QueryID::NONE);
		const auto turn = controller->hear();
		ASSERT_EQ(turn["kind"].String(), "turn");
		for(const auto & event : turn["events"].Vector())
			EXPECT_NE(event["event"].String(), "decided_by_bridge") << "turn " << day;
		decision = turn["id"].Integer();
		EXPECT_TRUE(controller->ask(request("\"cmd\":\"end_turn\""))["ok"].Bool());
	}
	EXPECT_EQ(authority.count<EndTurn>(), 4);
}

TEST_F(BridgeSeat, aLostControllerLeavesASeatThatStillEndsItsTurns)
{
	start();
	openTurn();
	controller->hangUp();
	EXPECT_TRUE(eventually([&] { return authority.count<EndTurn>() == 1; }));
	bridgeSeat->yourTurn(QueryID(2));
	EXPECT_TRUE(eventually([&] { return authority.count<EndTurn>() == 2; }));
}

TEST_F(BridgeSeat, finishingWhileTheControllerThinksReturnsAtOnce)
{
	start();
	openTurn();
	const auto before = std::chrono::steady_clock::now();
	bridgeSeat->finish();
	EXPECT_LT(std::chrono::steady_clock::now() - before, std::chrono::seconds(5));
	EXPECT_EQ(authority.count<EndTurn>(), 0);
}

TEST(BridgeJson, mergePatchCarriesOnlyWhatChanged)
{
	const auto read = [](const std::string & json) { return JsonNode(json.data(), json.size(), "test"); };
	const auto before = read(R"({"a":{"x":1,"y":2},"b":[1,2],"c":3})");
	const auto after = read(R"({"a":{"x":1,"y":5},"b":[1,2],"d":4})");
	EXPECT_EQ(bridge::mergePatch(before, before), std::nullopt);
	EXPECT_EQ(bridge::oneLine(*bridge::mergePatch(before, after)), R"({"a":{"y":5},"c":null,"d":4})");
}

TEST(BridgeJson, aMessageIsOneLineOfStandardJson)
{
	JsonNode node;
	node["text"] = JsonNode("two\nlines, \"quoted\" and a \\n");
	node["list"].Vector() = {JsonNode(true), JsonNode(int64_t{-3}), JsonNode(0.25)};
	EXPECT_EQ(bridge::oneLine(node), "{\"list\":[true,-3,0.25],\"text\":\"two\\u000alines, \\\"quoted\\\" and a \\\\n\"}");
}
