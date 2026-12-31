/*
 * BonusGraphQuery.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "BonusGraphQuery.h"
#include "Propagators.h"
#include "Updaters.h"
#include <type_traits>
#include <unordered_set>

class LiveBonusGraphQuery final : public BonusGraphQuery
{
public:
	const BonusList & local(const CBonusSystemNode & node) const override { return node.bonuses; }
	const TCNodesVector & parents(const CBonusSystemNode & node) const override { return node.parentsToInherit; }
	const TNodesVector & propagatingParents(const CBonusSystemNode & node) const override { return node.parentsToPropagate; }
	const TNodesVector & children(const CBonusSystemNode & node) const override { return node.children; }
	BonusEvaluationContext evaluation(const CBonusSystemNode & node) const override { return node; }
};

namespace
{
struct NoObservation {};
template<class Observer>
void collectBonusGraphImpl(const BonusGraphQuery & graph, const CBonusSystemNode & node,
	BonusList & out, Observer & observer)
{
	BonusList beforeUpdate;
	for(const auto * parent : graph.parents(node))
		collectBonusGraphImpl(graph, *parent, beforeUpdate, observer);
	const auto & local = graph.local(node);
	local.getAllBonuses(beforeUpdate);
	if constexpr(!std::is_same_v<Observer, NoObservation>) observer.local(beforeUpdate, local, node);
	const auto context = graph.evaluation(node);
	for(const auto & bonus : beforeUpdate)
	{
		auto updated = bonus->updater ? bonus->updater->createUpdatedBonus(bonus, context) : bonus;
		out.push_back(updated);
		if constexpr(!std::is_same_v<Observer, NoObservation>) observer.updated(beforeUpdate, static_cast<size_t>(&bonus - &beforeUpdate[0]), out, updated, node, context);
	}
	if constexpr(!std::is_same_v<Observer, NoObservation>) observer.retire(beforeUpdate);
}
}

void collectBonusGraph(const BonusGraphQuery & graph, const CBonusSystemNode & node, BonusList & out)
{
	NoObservation observer;
	collectBonusGraphImpl(graph, node, out, observer);
}

void collectBonusGraphObserved(const BonusGraphQuery & graph, const CBonusSystemNode & node,
	BonusList & out, BonusCollectionObserver & observer)
{
	collectBonusGraphImpl(graph, node, out, observer);
}

void collectLiveBonusGraph(const CBonusSystemNode & node, BonusList & out)
{
	collectBonusGraph(liveBonusGraph(), node, out);
}

const BonusGraphQuery & liveBonusGraph()
{
	static const LiveBonusGraphQuery access;
	return access;
}

bool bonusSourceOnly(BonusNodeType type)
{
	switch(type)
	{
	case BonusNodeType::CREATURE:
	case BonusNodeType::ARTIFACT:
	case BonusNodeType::ARTIFACT_INSTANCE:
	case BonusNodeType::BOAT:
		return true;
	default:
		return false;
	}
}

void bonusRedParents(const BonusGraphQuery & graph, const CBonusSystemNode & node, TCNodesVector & out)
{
	for(const auto * parent : graph.parents(node))
		if(bonusSourceOnly(parent->getNodeType()))
			out.push_back(parent);
	if(!bonusSourceOnly(node.getNodeType()))
		for(const auto * child : graph.children(node))
			out.push_back(child);
}

void bonusRedChildren(const BonusGraphQuery & graph, const CBonusSystemNode & node, TCNodesVector & out)
{
	for(const auto * parent : graph.propagatingParents(node))
		if(!bonusSourceOnly(parent->getNodeType()))
			out.push_back(parent);
	if(bonusSourceOnly(node.getNodeType()))
		for(const auto * child : graph.children(node))
			out.push_back(child);
}

static void addRedAncestors(const BonusGraphQuery & graph, const CBonusSystemNode & node, TCNodesVector & out,
	std::unordered_set<const CBonusSystemNode *> & visited)
{
	TCNodesVector parents;
	bonusRedParents(graph, node, parents);
	for(const auto * parent : parents)
	{
		if(!visited.insert(parent).second)
			continue;
		out.push_back(parent);
		addRedAncestors(graph, *parent, out, visited);
	}
}

void bonusRedAncestors(const BonusGraphQuery & graph, const CBonusSystemNode & node, TCNodesVector & out)
{
	std::unordered_set<const CBonusSystemNode *> visited;
	addRedAncestors(graph, node, out, visited);
}

std::shared_ptr<Bonus> propagatedBonus(const std::shared_ptr<Bonus> & bonus,
	const CBonusSystemNode & destination, const BonusEvaluationContext & source)
{
	// Legacy predicate accepts a mutable pointer; first-party implementations
	// inspect node type only. No graph writes are performed by this helper.
	if(!bonus->propagator->shouldBeAttached(const_cast<CBonusSystemNode *>(&destination)))
		return nullptr;
	return bonus->propagationUpdater ? bonus->propagationUpdater->createUpdatedBonus(bonus, source) : bonus;
}

bool removePropagatedBonus(BonusList & local, const std::shared_ptr<Bonus> & bonus)
{
	if(bonus->propagationUpdater)
	{
		const auto before = local.size();
		local.remove_if([bonus](const auto & candidate)
		{
			return candidate->propagationUpdater && candidate->propagationUpdater == bonus->propagationUpdater;
		});
		return before != local.size();
	}
	return (local -= bonus) != 0;
}
