/* AIStatus.cpp, part of VCMI engine; GPL v2.0 or later. */
#include "StdInc.h"
#include "AIGateway.h"
#include "Engine/Nullkiller.h"
#include "../../lib/callback/CCallback.h"

namespace NK2AI
{
AIStatus::AIStatus(AIGateway * aiGw)
	: aiGw(aiGw)
{
	battle = NO_BATTLE;
	havingTurn = false;
	ongoingHeroMovement = false;
	ongoingChannelProbing = false;
}

AIStatus::~AIStatus()
{

}

void AIStatus::setBattle(BattleState BS)
{
	std::unique_lock<std::mutex> lock(mx);
	LOG_TRACE_PARAMS(logAi, "battle state=%d", (int)BS);
	battle = BS;
	cv.notify_all();
}

BattleState AIStatus::getBattle()
{
	std::unique_lock<std::mutex> lock(mx);
	return battle;
}

void AIStatus::addQuery(QueryID ID, std::string description)
{
	if(ID == QueryID(-1))
	{
		logAi->debug("The \"query\" has an id %d, it'll be ignored as non-query. Description: %s", ID, description);
		return;
	}

	assert(ID.getNum() >= 0);
	std::unique_lock<std::mutex> lock(mx);

	assert(!vstd::contains(remainingQueries, ID));

	remainingQueries[ID] = description;
	++queriesSeen;

	cv.notify_all();
	logAi->debug("Adding query %d - %s. Total queries count: %d", ID, description, remainingQueries.size());
}

void AIStatus::removeQuery(QueryID ID)
{
	assert(vstd::contains(remainingQueries, ID));

	std::string description = remainingQueries[ID];
	remainingQueries.erase(ID);

	cv.notify_all();
	logAi->debug("Removing query %d - %s. Total queries count: %d", ID, description, remainingQueries.size());
}

int AIStatus::getQueriesCount()
{
	std::unique_lock<std::mutex> lock(mx);
	return static_cast<int>(remainingQueries.size());
}

int AIStatus::getQueriesSeen()
{
	std::unique_lock<std::mutex> lock(mx);
	return queriesSeen;
}

void AIStatus::startedTurn()
{
	std::unique_lock<std::mutex> lock(mx);
	havingTurn = true;
	cv.notify_all();
}

void AIStatus::madeTurn()
{
	std::unique_lock<std::mutex> lock(mx);
	havingTurn = false;
	cv.notify_all();
}

bool AIStatus::busy() const
{
	return battle != NO_BATTLE || !remainingQueries.empty() || !objectsBeingVisited.empty() || ongoingHeroMovement;
}

void AIStatus::waitTillFree()
{
	std::unique_lock<std::mutex> lock(mx);
	for(;;)
	{
		while(busy())
		{
			cv.wait_for(lock, std::chrono::milliseconds(10));
			aiGw->nullkiller->makingTurnInterruption.interruptionPoint();
		}
		// Freedom is often learned from notifications (BattleEnded, visit and movement ends)
		// produced by a battle interface's request rather than by this AI's own request. The
		// authority sends that request's later consequences, such as a level-up deferred until
		// the movement query ended, before answering it. Acting now would submit a command the
		// authority refuses behind the new query, so receive every earlier answer, then recheck.
		const auto callback = aiGw->cc;
		if(!callback)
			return;
		const int mark = callback->requestMark();
		if(!callback->requestsPendingBefore(mark))
			return;
		// The authority answers every request it receives, even a refused one. Bound the wait
		// anyway: a request lost in transport or across game end must not stall the turn.
		const auto started = std::chrono::steady_clock::now();
		const auto deadline = started + std::chrono::seconds(10);
		while(callback->requestsPendingBefore(mark))
		{
			if(std::chrono::steady_clock::now() >= deadline)
			{
				logAi->error("Requests sent before %d are still unanswered after 10 s; continuing without them", mark);
				return;
			}
			cv.wait_for(lock, std::chrono::milliseconds(1));
			aiGw->nullkiller->makingTurnInterruption.interruptionPoint();
		}
		logAi->debug("Waited %d us for answers to requests sent before %d",
			std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count(), mark);
	}
}

bool AIStatus::haveTurn()
{
	std::unique_lock<std::mutex> lock(mx);
	return havingTurn;
}

void AIStatus::attemptedAnsweringQuery(QueryID queryID, int answerRequestID)
{
	std::unique_lock<std::mutex> lock(mx);
	assert(vstd::contains(remainingQueries, queryID));
	std::string description = remainingQueries[queryID];
	logAi->debug("Attempted answering query %d - %s. Request id=%d. Waiting for results...", queryID, description, answerRequestID);
	requestToQueryID[answerRequestID] = queryID;
}

void AIStatus::receivedAnswerConfirmation(int answerRequestID, int result)
{
	std::unique_lock<std::mutex> lock(mx);
	assert(vstd::contains(requestToQueryID, answerRequestID));
	QueryID query = requestToQueryID[answerRequestID];
	assert(vstd::contains(remainingQueries, query));
	requestToQueryID.erase(answerRequestID);

	if(result)
	{
		removeQuery(query);
	}
	else
	{
		logAi->error("Something went really wrong, failed to answer query %d : %s", query.getNum(), remainingQueries[query]);
		//TODO safely retry
	}
}

void AIStatus::heroVisit(const CGObjectInstance * obj, bool started)
{
	std::unique_lock<std::mutex> lock(mx);
	if(started)
	{
		objectsBeingVisited.push_back(obj);
	}
	else
	{
		// There can be more than one object visited at the time (eg. hero visits Subterranean Gate
		// causing visit to hero on the other side.
		// However, we are guaranteed that start/end visit notification maintain stack order.
		assert(!objectsBeingVisited.empty());
		objectsBeingVisited.pop_back();
	}
	cv.notify_all();
}

void AIStatus::setMove(bool ongoing)
{
	std::unique_lock<std::mutex> lock(mx);
	ongoingHeroMovement = ongoing;
	cv.notify_all();
}

void AIStatus::setChannelProbing(bool ongoing)
{
	std::unique_lock<std::mutex> lock(mx);
	ongoingChannelProbing = ongoing;
	cv.notify_all();
}

bool AIStatus::channelProbing()
{
	return ongoingChannelProbing;
}
}
