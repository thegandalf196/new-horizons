/*
 * BonusGraphQuery.h, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once
#include "CBonusSystemNode.h"
#include "BonusEvaluationContext.h"

/// Storage access only. The shared algorithms own traversal and formula order.
class DLL_LINKAGE BonusGraphQuery
{
public:
	virtual ~BonusGraphQuery() = default;
	virtual const BonusList & local(const CBonusSystemNode & node) const = 0;
	virtual const TCNodesVector & parents(const CBonusSystemNode & node) const = 0;
	virtual const TNodesVector & propagatingParents(const CBonusSystemNode & node) const = 0;
	virtual const TNodesVector & children(const CBonusSystemNode & node) const = 0;
	virtual BonusEvaluationContext evaluation(const CBonusSystemNode & node) const = 0;
};

DLL_LINKAGE void collectBonusGraph(const BonusGraphQuery & graph, const CBonusSystemNode & node,
	BonusList & out, bool inherited = false);
DLL_LINKAGE void collectLiveBonusGraph(const CBonusSystemNode & node, BonusList & out, bool inherited);
DLL_LINKAGE const BonusGraphQuery & liveBonusGraph();
DLL_LINKAGE bool bonusSourceOnly(BonusNodeType type);
/// The nodes are appended in the order in which they were attached, never in the order of their
/// addresses: the order of the ancestors becomes the order of the bonuses a new parent receives.
DLL_LINKAGE void bonusRedParents(const BonusGraphQuery & graph, const CBonusSystemNode & node, TCNodesVector & out);
DLL_LINKAGE void bonusRedChildren(const BonusGraphQuery & graph, const CBonusSystemNode & node, TCNodesVector & out);
/// Each ancestor once, also when several paths lead to it.
DLL_LINKAGE void bonusRedAncestors(const BonusGraphQuery & graph, const CBonusSystemNode & node, TCNodesVector & out);
/// Existing shouldBeAttached predicate and propagationUpdater source context.
DLL_LINKAGE std::shared_ptr<Bonus> propagatedBonus(const std::shared_ptr<Bonus> & bonus,
	const CBonusSystemNode & destination, const BonusEvaluationContext & source);
DLL_LINKAGE bool removePropagatedBonus(BonusList & local, const std::shared_ptr<Bonus> & bonus);

/// Optional cold capture observer; the native collector remains the only owner
/// of updater, limitation and hero-rating suppression order. No observer can
/// affect collection decisions. Borrowed lists/contexts live only in the call.
class DLL_LINKAGE BonusCollectionObserver
{
public:
	virtual ~BonusCollectionObserver() = default;
	virtual void local(const BonusList & destination, const BonusList & records,
		const CBonusSystemNode & exporter) = 0;
	virtual void updated(const BonusList & input, size_t index, const BonusList & output,
		const std::shared_ptr<Bonus> & value, const CBonusSystemNode & node,
		const BonusEvaluationContext & context, bool inheritedPrimary, bool retained) = 0;
	virtual void retire(const BonusList & temporary) = 0;
};
DLL_LINKAGE void collectBonusGraphObserved(const BonusGraphQuery & graph, const CBonusSystemNode & node,
	BonusList & out, BonusCollectionObserver & observer, bool inherited = false);
