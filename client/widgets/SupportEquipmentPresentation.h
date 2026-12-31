/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <string>
#include <cstdint>
class CArtifact;
class CGHeroInstance;
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace supportEquipmentPresentation
{
std::string description(const CArtifact & artifact, const CGHeroInstance * hero);
/// Name, slot and description, for a popup.
std::string popupText(const CArtifact & artifact, const CGHeroInstance * hero);
/// Faction Tent variant of a deployed First Aid Tent (its hero's equipped Tent), or nullptr.
const CArtifact * deployedTentVariant(const CBattleInfoCallback & battle, const battle::Unit & unit);
/// Creature portrait index for a battle unit; a deployed faction Tent shows its own variant portraits.
int32_t unitIconIndex(const CBattleInfoCallback & battle, const battle::Unit & unit);
}
