/*
 * BattleResultReplyTest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../../client/battle/BattleResultReply.h"
#include <stdexcept>

TEST(BattleResultReplyTest, LateWellspringLogAfterDismissalDoesNotReachARetiredOrDifferentBattle)
{
	struct LogView
	{
		BattleID id;
		std::vector<std::string> transcript;
		BattleID getBattleID() const { return id; }
		void displayBattleLog(const std::vector<std::string> & lines) { transcript.insert(transcript.end(), lines.begin(), lines.end()); }
	};
	const BattleID oldBattle(7);
	auto view = std::make_shared<LogView>();
	view->id = oldBattle;
	const std::vector<std::string> lines{"Infernal Wellspring restores 5 Normal Spell Points after victory."};
	displayLiveBattleLog(view, oldBattle, lines);
	EXPECT_EQ(view->transcript, lines);
	view.reset();
	displayLiveBattleLog(view, oldBattle, lines);
	view = std::make_shared<LogView>();
	view->id = BattleID(8);
	displayLiveBattleLog(view, oldBattle, lines);
	EXPECT_TRUE(view->transcript.empty());
}

TEST(BattleResultReplyTest, AbsentQueryDoesNotSendEitherResultChoice)
{
	unsigned calls = 0;
	const auto sender = [&](int, QueryID) { ++calls; };
	for(int choice : {0, 1})
		sendBattleResultReply(choice, QueryID::NONE, sender);
	EXPECT_EQ(calls, 0u);
}

TEST(BattleResultReplyTest, ValidQuerySendsExactlyOneUnchangedReplyPerChoice)
{
	const QueryID query(17);
	for(int choice : {0, 1})
	{
		unsigned calls = 0;
		sendBattleResultReply(choice, query, [&](int actualChoice, QueryID actualQuery)
		{
			++calls;
			EXPECT_EQ(actualChoice, choice);
			EXPECT_EQ(actualQuery, query);
		});
		EXPECT_EQ(calls, 1u);
	}
}

TEST(BattleResultReplyTest, NoQueryIgnoresSenderAndValidQueryPropagatesSenderFailure)
{
	unsigned calls = 0;
	const auto sender = [&](int, QueryID)
	{
		++calls;
		throw std::runtime_error("Expected reply failure");
	};
	EXPECT_NO_THROW(sendBattleResultReply(0, QueryID::NONE, sender));
	EXPECT_EQ(calls, 0u);
	EXPECT_THROW(sendBattleResultReply(0, QueryID(17), sender), std::runtime_error);
	EXPECT_EQ(calls, 1u);
}
