/*
 * CQuery.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "QueriesProcessor.h"

#include "CQuery.h"

QueriesProcessor::QueryMutation::QueryMutation(QueriesProcessor & owner)
	: owner(&owner), initialSerial(owner.mutationSerial)
{
	++owner.mutationDepth;
}

QueriesProcessor::QueryMutation::~QueryMutation()
{
	// Completion may publish packets. Never publish or throw while unwinding.
	if(owner)
		--owner->mutationDepth;
}

void QueriesProcessor::QueryMutation::complete()
{
	auto * processor = owner;
	owner = nullptr;
	--processor->mutationDepth;
	if(initialSerial != processor->mutationSerial)
		processor->completeMovementNotifications();
}

void QueriesProcessor::deferMovementEnd(PlayerColor player, std::function<void()> notification)
{
	assert(player.isValidPlayer());
	pendingMovementEnds.at(player.getNum()) = std::move(notification);
}

void QueriesProcessor::cancelMovementEnd(PlayerColor player)
{
	assert(player.isValidPlayer());
	pendingMovementEnds.at(player.getNum()) = {};
}

void QueriesProcessor::completeMovementNotifications(const std::function<void()> & continuation)
{
	QueryMutation mutation(*this);
	continuation();
	mutation.complete();
	// A silent discard need not have changed the lifecycle serial.
	completeMovementNotifications();
}

void QueriesProcessor::completeMovementNotifications()
{
	if(mutationDepth || dispatchingMovementEnds)
		return;
	dispatchingMovementEnds = true;
	try
	{
		for(bool dispatched = true; dispatched;)
		{
			dispatched = false;
			for(size_t player = 0; player < pendingMovementEnds.size(); ++player)
			{
				if(!pendingMovementEnds[player] || !queries[player].empty())
					continue;
				// Remove before invocation. Re-scan after callbacks because nested
				// completion may enqueue this player or an earlier one again.
				auto notification = std::move(pendingMovementEnds[player]);
				pendingMovementEnds[player] = {};
				notification();
				dispatched = true;
			}
		}
	}
	catch(...)
	{
		dispatchingMovementEnds = false;
		throw;
	}
	dispatchingMovementEnds = false;
}

void QueriesProcessor::popQuery(PlayerColor player, QueryPtr query)
{
	LOG_TRACE_PARAMS(logGlobal, "player='%s', query='%s'", player % query);
	if(topQuery(player) != query)
	{
		logGlobal->trace("Cannot remove, not a top!");
		return;
	}

	const auto idx = static_cast<size_t>(player.getNum());
	assert(query);

	auto & stack = queries.at(idx);
	stack.pop_back();
	++mutationSerial;
	auto nextQuery = topQuery(player);

	query->onRemoval(player);

	//Exposure on query below happens only if removal didn't trigger any new query
	if(nextQuery && nextQuery == topQuery(player))
		nextQuery->onExposure(query);

	if(queriesStackListener)
		queriesStackListener->onQueryStackChanged(player);
}

void QueriesProcessor::popQuery(const CQuery &query)
{
	LOG_TRACE_PARAMS(logGlobal, "query='%s'", query);

	assert(query.players.size());
	QueryMutation mutation(*this);
	const auto players = query.players;
	const auto description = logGlobal->isTraceEnabled() ? query.toString() : std::string();
	for(auto player : players)
	{
		auto top = topQuery(player);
		if(top.get() == &query)
			popQuery(top);
		else
		{
			if(logGlobal->isTraceEnabled())
			{
				const auto idx = static_cast<size_t>(player.getNum());

				logGlobal->trace("Cannot remove query %s", description);
				logGlobal->trace("Queries found:");
				for(const auto & q : queries.at(idx))
				{
					logGlobal->trace(q->toString());
				}
			}
		}
	}
	mutation.complete();
}

void QueriesProcessor::popQuery(QueryPtr query)
{
	QueryMutation mutation(*this);
	for(auto player : query->players)
		popQuery(player, query);
	mutation.complete();
}

void QueriesProcessor::discardQuery(const QueryPtr & query)
{
	if(!query) return;
	for(auto & stack : queries)
		std::erase(stack, query);
}

void QueriesProcessor::addQuery(QueryPtr query)
{
	QueryMutation mutation(*this);
	for(auto player : query->players)
		addQuery(player, query);
	mutation.complete();
}

void QueriesProcessor::addQuery(PlayerColor player, QueryPtr query)
{
	LOG_TRACE_PARAMS(logGlobal, "player='%d', query='%s'", player.getNum() % query);

	const auto idx = static_cast<size_t>(player.getNum());
	assert(query);
	auto & stack = queries.at(idx);
	// Prevent adding the same query twice in a row
	if(!stack.empty() && stack.back() == query)
		return;
	query->onAdding(player);
	queries.at(idx).push_back(query);
	++mutationSerial;
	query->onAdded(player);

	if(queriesStackListener)
		queriesStackListener->onQueryStackChanged(player);
}

QueryPtr QueriesProcessor::topQuery(PlayerColor player)
{
	assert(player.isValidPlayer());
	if(!player.isValidPlayer())
		return nullptr;

	return vstd::backOrNull(queries[player]);
}

void QueriesProcessor::popIfTop(QueryPtr query)
{
	LOG_TRACE_PARAMS(logGlobal, "query='%d'", query);
	if(!query)
	{
		logGlobal->error("The query is nullptr! Ignoring.");
		return;
	}

	popIfTop(*query);
}

void QueriesProcessor::popIfTop(const CQuery & query)
{
	QueryMutation mutation(*this);
	const auto players = query.players;
	for(PlayerColor color : players)
		if(topQuery(color).get() == &query)
			popQuery(color, topQuery(color));
	mutation.complete();
}

QueriesProcessor::AllQueriesViewConst QueriesProcessor::allQueries() const
{
	return AllQueriesViewConst(queries);
}

QueriesProcessor::AllQueriesView QueriesProcessor::allQueries()
{
	return AllQueriesView(queries);
}

QueryPtr QueriesProcessor::getQuery(QueryID queryID)
{
	for(auto & playerQueries : queries)
		for(auto & query : playerQueries)
			if(query->queryID == queryID)
				return query;
	return nullptr;
}

int QueriesProcessor::countQuery(const QueryPtr & query) const
{
	if(!query)
		return 0;

	int result = 0;
	for(const auto & currentQuery : allQueries())
	{
		if(currentQuery == query)
			++result;
	}
	return result;
}

void QueriesProcessor::setListener(IQueryStackListener * listener)
{
	queriesStackListener = listener;
}

