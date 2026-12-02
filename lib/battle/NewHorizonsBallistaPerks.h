/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>

class CGHeroInstance;
class CBattleInfoCallback;
class CSpell;
struct BattleAttackInfo;
struct DamageEstimation;
namespace battle { class Unit; }

/// War Machines Ballista perks that work with the hero's spellcasting:
/// Spell-Marked Quarry, Spell Conduit, Mana Bolts, Runic Bolts and Arcane Volley.
/// Round receipts live in the side's Cart effect state, so the server, the
/// client and AI projections read one value.
namespace newHorizonsBallistaPerks
{
enum class Perk : uint8_t
{
	SpellMarkedQuarry,
	SpellConduit,
	ManaBolts,
	RunicBolts,
	ArcaneVolley
};
constexpr int SPELL_MARKED_QUARRY_PERCENT = 125;
constexpr int SPELL_CONDUIT_REDUCTION = 2;
constexpr int ARCANE_VOLLEY_PERCENT = 50;
/// Runic Bolts: BattleAttackInfo/payload part of a split Ballista shot.
constexpr uint8_t RUNIC_PHYSICAL_HALF = 1;
constexpr uint8_t RUNIC_MAGICAL_HALF = 2;

DLL_LINKAGE bool hasPerk(const CGHeroInstance * hero, Perk perk);
/// The hero commanding a Ballista its owner controls, under canonical machine rules.
DLL_LINKAGE const CGHeroInstance * commander(const CBattleInfoCallback & battle, const battle::Unit * ballista);
/// Final multiplier percent of a Ballista shot at a stack carrying one of the hero's harmful spells.
DLL_LINKAGE int spellMarkedQuarryPercent(const CBattleInfoCallback & battle, const BattleAttackInfo & attack);
/// Mana Bolts: 2 + Siege / 20, rounded down.
DLL_LINKAGE int manaBoltsRecovery(const CGHeroInstance * hero);
/// Spell Conduit: the caster's pending reduction for this round (cost 2 lower, minimum 1).
DLL_LINKAGE int32_t conduitCost(const CBattleInfoCallback & battle, const CGHeroInstance * caster, int32_t cost);
/// Whether this Ballista shot splits under Runic Bolts (only an unsplit physical shot).
DLL_LINKAGE bool runicBolts(const CBattleInfoCallback & battle, const BattleAttackInfo & attack);
/// Sum of the two halves; kills are recounted for the combined damage.
DLL_LINKAGE DamageEstimation combineRunicHalves(const BattleAttackInfo & attack,
	const DamageEstimation & physical, const DamageEstimation & magical);
/// Arcane Volley: the surviving, controlled Ballista that answers this hero spell, if any.
DLL_LINKAGE const battle::Unit * arcaneVolleyBallista(const CBattleInfoCallback & battle,
	const CGHeroInstance & hero, const CSpell & spell, const battle::Unit * target);
}
