/*
 * CBonusSystemNode.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "BonusSerializationContext.h"

#include "BonusList.h"
#include "IBonusBearer.h"
#include "../battle/MechanicsPresence.h"

#include "../serializer/Serializeable.h"

#include <tbb/concurrent_hash_map.h>

class PreparedBonusGraphStorage;

/// Only for membership: it is ordered by address, which differs between runs.
using TCNodes = std::set<const CBonusSystemNode *>;
using TNodesVector = std::vector<CBonusSystemNode *>;
using TCNodesVector = std::vector<const CBonusSystemNode *>;

class DLL_LINKAGE CBonusSystemNode : public virtual IBonusBearer, public virtual Serializeable, public boost::noncopyable
{
public:
	struct HashStringCompare {
		static size_t hash(const std::string& data)
		{
			std::hash<std::string> hasher;
			return hasher(data);
		}
		static bool equal(const std::string& x, const std::string& y)
		{
			return x == y;
		}
	};

private:
	friend class PreparedBonusGraphStorage;
	friend class BonusEvaluationContext;
	friend class LiveBonusGraphQuery;
	static int32_t preparedGraphGeneration() noexcept;
	static bool reservePreparedGenerations(int32_t expected, int32_t final) noexcept;
	static void publishPreparedInvalidation(int32_t version, const TNodesVector & targets) noexcept;

	/// List of bonuses that affect this node, whether local, or propagated to this node
	BonusList bonuses;

	/// All accepted, updater-processed bonuses before stacking. Kept beside the
	/// stacked cache and guarded by the same tree version and lock.
	mutable BonusList cachedUnstackedBonuses;

	/// List of bonuses that ar ecoming from this node.
	/// Also includes nodes that are propagated away from this node, and might not affect this node itself
	BonusList exportedBonuses;

	TCNodesVector parentsToInherit; // we inherit bonuses from them
	TNodesVector parentsToPropagate; // we may attach our bonuses to them
	TNodesVector children;

	BonusNodeType nodeType;
	bool isHypotheticNode;

	mutable BonusList cachedBonuses;
	mutable battle::MechanicsPresence cachedMechanics;
	mutable bool cachedMechanicsReady = false;
	mutable int32_t cachedLast;
	std::atomic<int32_t> nodeChanged;

	void invalidateChildrenNodes(int32_t changeCounter);

	// Setting a value to cachingStr before getting any bonuses caches the result for later requests.
	// This string needs to be unique, that's why it has to be set in the following manner:
	// [property key]_[value] => only for selector
	using RequestsMap = tbb::concurrent_hash_map<std::string, std::pair<int32_t, TBonusListPtr>, HashStringCompare>;
	mutable RequestsMap cachedRequests;
	mutable std::shared_mutex sync;

	void getAllBonusesRec(BonusList &out, bool inherited = false) const;
	TConstBonusListPtr getAllBonusesWithoutCaching(const CSelector &selector) const;
	TConstBonusListPtr getUnstackedBonusesWithoutCaching(const CSelector & selector) const;
	void rebuildBonusCache() const;
	std::shared_ptr<Bonus> getUpdatedBonus(const std::shared_ptr<Bonus> & b, const TUpdaterPtr & updater) const;
	void limitBonuses(const BonusList &allBonuses, BonusList &out) const; //out will bo populed with bonuses that are not limited here

	/// Allows specialized nodes to reject propagated bonuses while retaining
	/// the rest of their bonus graph.
	virtual bool acceptsBonus(const Bonus & bonus) const { return true; }
	TNodesVector getRedChildren() const;

	void propagateBonus(const std::shared_ptr<Bonus> & b, const CBonusSystemNode & source);
	void unpropagateBonus(const std::shared_ptr<Bonus> & b);
	bool actsAsBonusSourceOnly() const;

	void newRedDescendant(CBonusSystemNode & descendant) const; //propagation needed
	void removedRedDescendant(CBonusSystemNode & descendant) const; //de-propagation needed

	std::string nodeShortInfo() const;

	void exportBonus(const std::shared_ptr<Bonus> & b);

protected:
	bool isIndependentNode() const; //node is independent when it has no parents nor children
	void exportBonuses();

public:
	explicit CBonusSystemNode(BonusNodeType nodeType, bool isHypotetic);
	explicit CBonusSystemNode(BonusNodeType nodeType);
	virtual ~CBonusSystemNode();

	TConstBonusListPtr getAllBonuses(const CSelector &selector, const std::string &cachingStr = "") const override;
	TConstBonusListPtr getUnstackedBonuses(const CSelector & selector) const override;
	/// The unstacked bonuses this node would have with one more bonus of its own. Changes nothing and is not cached.
	TConstBonusListPtr getBonusesSupposing(const std::shared_ptr<Bonus> & supposed, const CSelector & selector) const;

	/// Returns first bonus matching selector
	std::shared_ptr<const Bonus> getFirstBonus(const CSelector & selector) const;

	/// Provides write access to first bonus from this node that matches selector
	std::shared_ptr<Bonus> getLocalBonus(const CSelector & selector);

	void attachTo(CBonusSystemNode & parent);
	void attachToSource(const CBonusSystemNode & parent);
	void detachFrom(CBonusSystemNode & parent);
	void detachFromSource(const CBonusSystemNode & parent);
	void detachFromAll();
	virtual void addNewBonus(const std::shared_ptr<Bonus>& b);
	void accumulateBonus(const std::shared_ptr<Bonus>& b); //add value of bonus with same type/subtype or create new

	void removeBonus(const std::shared_ptr<Bonus>& b);
	void removeBonuses(const CSelector & selector);
	void removeBonusesRecursive(const CSelector & s);

	///updates count of remaining turns and removes outdated bonuses by selector
	void reduceBonusDurations(const CSelector &s);
	virtual std::string bonusToString(const std::shared_ptr<Bonus>& bonus) const {return "";}; //description or bonus name
	virtual std::string nodeName() const;
	/// Expanded hero A/D ratings are not passive creature statistics.
	virtual bool isPrimaryRatingNode() const { return false; }
	bool isHypothetic() const { return isHypotheticNode; }

	void validateExportedBonusSerialization(BonusSerializationContext context) const
	{
		exportedBonuses.validateAdjacencyCapabilitySerialization(context);
	}
	BonusList & getExportedBonusList();
	const BonusList & getExportedBonusList() const;
	BonusNodeType getNodeType() const;
	const TCNodesVector & getParentNodes() const;

	void nodeHasChanged();
	struct DLL_LINKAGE PreparedLocalBonusReplacement
	{
		BonusList exported;
		BonusList accepted;
	};
	/// Stages exact local lists without refresh hooks. Propagated local bonuses
	/// must retain their existing pointer; changing propagation needs another API.
	std::unique_ptr<PreparedLocalBonusReplacement> prepareLocalBonusReplacement(
		const std::vector<std::shared_ptr<Bonus>> & replacement);
	void commitLocalBonusReplacement(const PreparedLocalBonusReplacement & prepared) noexcept;

	int32_t getTreeVersion() const override;
	/// Reuses existing cache publication. Stale/unprepared is unknown, without
	/// triggering a bonus-tree query. Specialized query providers opt in explicitly.
	bool cachedMayHaveBonusType(BonusType type) const;

	virtual PlayerColor getOwner() const
	{
		return PlayerColor::NEUTRAL;
	}

	template <typename Handler> void serialize(Handler &h)
	{
		if(h.saving)
			validateExportedBonusSerialization(BonusSerializationContext::fromHandler(h));
		h & nodeType;
		h & exportedBonuses;

		if(!h.saving && h.loadingGamestate)
			exportBonuses();
	}

	friend class CBonusProxy;
};
