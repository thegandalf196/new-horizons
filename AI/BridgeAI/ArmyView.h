/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BridgeJson.h"

class CArmedInstance;
class CCreatureSet;
class CGHeroInstance;
struct ArmyDescriptor;

namespace bridge
{
/// The player's own troops, stack by stack. With a commander each stack also carries what the
/// match's Leadership rule says about it: its maximum (Hard) or its efficiency (Soft).
JsonNode armyView(const CCreatureSet & army, const CGHeroInstance * commander);
/// Somebody else's troops as the interface shows them: exact numbers or count bands.
JsonNode foreignArmyView(const ArmyDescriptor & army);
/// Count band of one stack, such as "20-49".
std::string band(int quantityId);
/// Lowest and highest number of creatures in the band; the open-ended last band is closed at 2000.
std::pair<int, int> bandLimits(int quantityId);
/// How much of each stack of `from` the hero `to` can take in under the match's Leadership rule.
JsonNode armyFit(const CArmedInstance & from, const CGHeroInstance & to);
}
