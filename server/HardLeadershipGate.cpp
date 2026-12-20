/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HardLeadershipGate.h"

#include "CGameHandler.h"
#include "../lib/CPlayerState.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/army/CStackInstance.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/networkPacks/StackLocation.h"

#include <array>
#include <map>
#include <optional>

namespace hardLeadershipGate
{
namespace
{
namespace hard = newHorizonsHeroes::hardLeadership;
using newHorizonsHeroes::RecruitmentSlot;
using Projection = std::array<std::optional<RecruitmentSlot>, GameConstants::ARMY_SIZE>;

int prevalidatedDepth = 0;

class PackProjection
{
public:
	explicit PackProjection(CGameHandler & handler) : handler(handler) {}

	/// False when the pack only removes creatures, which Hard never blocks.
	bool project(const CGarrisonOperationPack & pack)
	{
		if(const auto * move = dynamic_cast<const RebalanceStacks *>(&pack))
			rebalance(*move);
		else if(const auto * moves = dynamic_cast<const BulkRebalanceStacks *>(&pack))
			for(const auto & each : moves->moves) rebalance(each);
		else if(const auto * swap = dynamic_cast<const SwapStacks *>(&pack))
		{
			auto first = slot(swap->srcArmy, swap->srcSlot);
			auto second = slot(swap->dstArmy, swap->dstSlot);
			assign(swap->srcArmy, swap->srcSlot, second);
			assign(swap->dstArmy, swap->dstSlot, first);
		}
		else if(const auto * insert = dynamic_cast<const InsertNewStack *>(&pack))
			assign(insert->army, insert->slot, RecruitmentSlot{insert->slot, insert->type, insert->count});
		else if(const auto * change = dynamic_cast<const ChangeStackCount *>(&pack))
		{
			auto current = slot(change->army, change->slot);
			const int64_t before = current ? current->count : 0;
			const int64_t after = change->mode == ChangeValueMode::ABSOLUTE ? change->count : before + change->count;
			if(after <= before || !current) return false;
			current->count = after;
			assign(change->army, change->slot, current);
		}
		else if(const auto * type = dynamic_cast<const SetStackType *>(&pack))
		{
			auto current = slot(type->army, type->slot);
			if(!current) return false;
			current->creature = type->type;
			assign(type->army, type->slot, current);
		}
		else if(const auto * trained = dynamic_cast<const RecruitTrainedStack *>(&pack))
			assign(trained->change.army, trained->change.slot, RecruitmentSlot{trained->change.slot,
				trained->change.creature, int64_t(trained->change.expectedCount) + trained->change.recruitedCount});
		else
			return false; // EraseStack and any future removal-only pack
		return true;
	}

	const std::map<ObjectInstanceID, Projection> & armies() const { return projected; }

private:
	Projection & army(ObjectInstanceID id)
	{
		const auto found = projected.find(id);
		if(found != projected.end()) return found->second;
		Projection result;
		if(const auto * armed = dynamic_cast<const CArmedInstance *>(handler.gameInfo().getObj(id, false)))
			for(const auto & [position, stack] : armed->Slots())
				if(stack && position.validSlot())
					result[position.getNum()] = RecruitmentSlot{position, stack->getCreatureID(), stack->getCount()};
		return projected[id] = result;
	}

	std::optional<RecruitmentSlot> slot(ObjectInstanceID id, SlotID position)
	{
		if(!position.validSlot()) return std::nullopt;
		return army(id)[position.getNum()];
	}

	void assign(ObjectInstanceID id, SlotID position, std::optional<RecruitmentSlot> value)
	{
		if(!position.validSlot()) return;
		if(value)
		{
			value->slot = position;
			if(value->count <= 0) value.reset();
		}
		army(id)[position.getNum()] = value;
	}

	void rebalance(const RebalanceStacks & move)
	{
		auto source = slot(move.srcArmy, move.srcSlot);
		if(!source || move.count <= 0) return;
		auto destination = slot(move.dstArmy, move.dstSlot);
		if(!destination) destination = RecruitmentSlot{move.dstSlot, source->creature, 0};
		destination->count += move.count;
		source->count -= move.count;
		assign(move.srcArmy, move.srcSlot, source);
		assign(move.dstArmy, move.dstSlot, destination);
	}

	CGameHandler & handler;
	std::map<ObjectInstanceID, Projection> projected;
};

hard::ArmySlots flatten(const Projection & projection)
{
	hard::ArmySlots result;
	for(const auto & entry : projection)
		if(entry && entry->count > 0)
			result.push_back(*entry);
	return result;
}
}

std::optional<std::pair<const CGHeroInstance *, hard::Verdict>> check(CGameHandler & handler,
	const CGarrisonOperationPack & pack)
{
	if(PrevalidatedScope::active()) return std::nullopt;
	PackProjection projection(handler);
	if(!projection.project(pack)) return std::nullopt;
	for(const auto & [id, army] : projection.armies())
	{
		const auto * hero = dynamic_cast<const CGHeroInstance *>(handler.gameInfo().getObj(id, false));
		if(!hero || !hard::active(*hero)) continue;
		const auto verdict = hard::evaluate(*hero, hard::slotsOf(*hero), flatten(army));
		if(!verdict.accepted()) return std::make_pair(hero, verdict);
	}
	return std::nullopt;
}

bool admit(CGameHandler & handler, const CGarrisonOperationPack & pack)
{
	const auto rejection = check(handler, pack);
	if(!rejection) return true;
	reject(handler, *rejection->first, rejection->second);
	return false;
}

int64_t largestAdmissible(CGameHandler & handler, const StackLocation & source,
	const StackLocation & destination, int64_t requested)
{
	if(requested <= 0) return 0;
	RebalanceStacks move;
	move.srcArmy = source.army;
	move.dstArmy = destination.army;
	move.srcSlot = source.slot;
	move.dstSlot = destination.slot;
	const auto legal = [&](int64_t count)
	{
		move.count = static_cast<TQuantity>(count);
		return !check(handler, move);
	};
	if(legal(requested)) return requested;
	// More creatures never make the destination more legal; the source only
	// changes composition when it gives up its whole stack (checked above).
	int64_t low = 0, high = requested - 1;
	while(low < high)
	{
		const int64_t middle = low + (high - low + 1) / 2;
		if(legal(middle)) low = middle;
		else high = middle - 1;
	}
	return low;
}

bool admitFinal(CGameHandler & handler, const CGHeroInstance & hero, std::span<const RecruitmentSlot> after)
{
	if(PrevalidatedScope::active() || !hard::active(hero)) return true;
	const auto verdict = hard::evaluate(hero, hard::slotsOf(hero), after);
	if(verdict.accepted()) return true;
	reject(handler, hero, verdict);
	return false;
}

void reject(CGameHandler & handler, const CGHeroInstance & hero, const hard::Verdict & verdict)
{
	logGlobal->info("Hard Leadership rejected: heroId=%d reason=%d slot=%d creatureId=%d count=%lld maximum=%lld",
		hero.id.getNum(), static_cast<int>(verdict.reason), verdict.stack.slot.getNum(),
		verdict.stack.creature.getNum(), static_cast<long long>(verdict.stack.count),
		static_cast<long long>(verdict.stack.maximum));
	const auto player = hero.getOwner();
	if(!player.isValidPlayer()) return;
	const auto * state = handler.gameInfo().getPlayerState(player, false);
	if(!state || state->status != EPlayerStatus::INGAME) return;
	InfoWindow notification;
	notification.player = player;
	notification.text = hard::rejectionMessage(hero, verdict);
	handler.sendAndApply(notification);
}

PrevalidatedScope::PrevalidatedScope() { ++prevalidatedDepth; }
PrevalidatedScope::~PrevalidatedScope() { --prevalidatedDepth; }
bool PrevalidatedScope::active() { return prevalidatedDepth > 0; }
}
