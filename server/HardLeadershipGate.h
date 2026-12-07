/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../lib/entities/hero/HardLeadershipAdmission.h"
#include "../lib/mapObjects/SkeletonTransformer.h"

#include <optional>
#include <utility>

class CArmedInstance;
class CCreatureSet;
class CGameHandler;
class CGHeroInstance;
struct CGarrisonOperationPack;
struct StackLocation;

/// Authoritative Hard Leadership admission for every garrison mutation.
/// Each stack primitive asks admit() before it publishes its pack; operations
/// that validated their complete final armies first run inside a
/// PrevalidatedScope so their intermediate packs are not judged one by one.
namespace hardLeadershipGate
{
/// Projects the pack onto every Hard hero army it touches and evaluates the
/// final armies. Removal packs (EraseStack, lowering a count) are never blocked.
/// On rejection, informs the hero's owner with the shared localized reason.
bool admit(CGameHandler & handler, const CGarrisonOperationPack & pack);
/// The same evaluation without informing anyone: the hero and reason that block the pack.
std::optional<std::pair<const CGHeroInstance *, newHorizonsHeroes::hardLeadership::Verdict>> check(
	CGameHandler & handler, const CGarrisonOperationPack & pack);
/// The most creatures (up to requested) one move can carry under Hard admission;
/// whole-stack drags and merges use it to fill to the cap and leave the rest.
int64_t largestAdmissible(CGameHandler & handler, const StackLocation & source,
	const StackLocation & destination, int64_t requested);

/// Validates one hero's complete projected army against its current army.
bool admitFinal(CGameHandler & handler, const CGHeroInstance & hero,
	std::span<const newHorizonsHeroes::RecruitmentSlot> after);

/// Sends the localized rejection to the hero's owner and logs it.
void reject(CGameHandler & handler, const CGHeroInstance & hero,
	const newHorizonsHeroes::hardLeadership::Verdict & verdict);

struct TransferResult
{
	int64_t offered = 0;
	int64_t accepted = 0;
	newHorizonsHeroes::hardLeadership::Verdict verdict;
	bool complete() const { return accepted == offered; }
};

/// Moves as much of the source army into the Hard hero as the final army
/// admits, in one validated bulk pack. The remainder stays at the source.
TransferResult transferPartial(CGameHandler & handler, const CArmedInstance & source, const CGHeroInstance & hero);
/// The whole source army or nothing. Informs the owner when it cannot fit.
bool transferAll(CGameHandler & handler, const CArmedInstance & source, const CGHeroInstance & hero);
/// BulkMoveArmy into a Hard hero: the legal part of every source stack, keeping
/// a required last creature at the source.
bool bulkMoveArmy(CGameHandler & handler, const CArmedInstance & source, const CGHeroInstance & hero, SlotID keepSlot);

/// A grant with no physical source (town building, script event): place the
/// legal part; the owner is told how many could not be admitted.
void grant(CGameHandler & handler, const CGHeroInstance & hero, const CCreatureSet & creatures);

/// Bulk merge into `target` fills it to its Hard maximum: lowers `remainingCapacity`,
/// or informs the owner and returns false when the stack has no room.
bool limitBulkMerge(CGameHandler & handler, const CArmedInstance & army, SlotID target, SlotID firstSource,
	int64_t & remainingCapacity);
/// One check of a complete Skeleton Transformer result before its first change.
bool admitConversion(CGameHandler & handler, const CGHeroInstance & hero,
	const newHorizonsSkeletonTransformer::Plan & plan);

class PrevalidatedScope
{
public:
	PrevalidatedScope();
	~PrevalidatedScope();
	PrevalidatedScope(const PrevalidatedScope &) = delete;
	PrevalidatedScope & operator=(const PrevalidatedScope &) = delete;
	static bool active();
};
}
