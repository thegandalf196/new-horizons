/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <optional>
class CGHeroInstance;
class CArmedInstance;
namespace horizons
{
struct Delivery { SlotID keep; double value; };
/// Why troops change hands. A courier feeds a clearly stronger army and prices the march the
/// receiver loses. Pooling is for a day on which every hero would rest: the weaker army, however
/// close in strength, gives the stronger one all it may still take, and the lost march costs nothing.
enum class Handover { COURIER, POOLING };
DLL_LINKAGE std::optional<Delivery> planDelivery(const CArmedInstance & donor, const CGHeroInstance & receiver,
	int day, std::optional<int> donorMovementOnArrival = std::nullopt, Handover purpose = Handover::COURIER);
/// How much of an army the hero can command, by its Leadership; 0 where the match has no such limit.
DLL_LINKAGE int64_t commandCapacity(const CGHeroInstance & hero);
/// Whether `donor` is the one of the two that gives when their armies are pooled: the hero with the
/// smaller command, then the weaker army, and of two equal ones the hero with the higher id, so exactly
/// one direction exists.
DLL_LINKAGE bool poolsInto(const CGHeroInstance & donor, const CGHeroInstance & receiver);
/// Whether a neutral stack that asks for Gold can join the hero: it comes whole or not at all, and an offer
/// accepted without room for it changes nothing on the map.
DLL_LINKAGE bool hasRoomForPaidJoiners(const CGHeroInstance & hero, CreatureID creature, int64_t count);
}
