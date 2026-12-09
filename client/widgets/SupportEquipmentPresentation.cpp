/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "SupportEquipmentPresentation.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/SupportMachineMarkers.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/PercentageFormatting.h"

namespace supportEquipmentPresentation
{
namespace
{
using TextOperations::formatBasisPoints;
std::string cart(FactionID faction, int siege)
{
	using namespace newHorizonsCartEffects;
	if(faction == FactionID::CASTLE)
		return "While the Wagon stands, allied creatures gain +" + std::to_string(wagonSpeed(siege)) + " Speed and the same Initiative, counted once.";
	if(faction == FactionID::RAMPART)
		return "While the Quiver stands, allied shooters have unlimited ammunition.";
	if(faction == FactionID::TOWER)
		return "While the Capacitor stands, each landed Mage or Arch Mage shot removes " + formatBasisPoints(capacitorShredBasisPoints(siege))
			+ " Magical Damage Reduction from its target until combat ends, down to zero.";
	if(faction == FactionID::INFERNO)
		return "Each chosen creature attack's first direct primary hit adds " + formatBasisPoints(hellforgeBasisPoints(siege)) + " of actual HP lost as Fire damage.";
	if(faction == FactionID::NECROPOLIS)
		return "While the Reliquary stands, each enemy creature killed adds a soul. The hero gains Spell Power equal to "
			+ formatBasisPoints(10000 + int64_t{std::max(0, siege)} * 10000 / 60) + " of the souls, up to "
			+ formatBasisPoints(5000 + int64_t{std::max(0, siege)} * 10000 / 120)
			+ " of battle-start Spell Power. The bonus is lost when the Reliquary is destroyed.";
	if(faction == FactionID::DUNGEON)
		return "Eligible ranged attacks pierce " + formatBasisPoints(obeliskBasisPoints(siege)) + " of positive remaining Creature Defense.";
	if(faction == FactionID::STRONGHOLD)
		return "While the Drum stands, allied creatures gain Attack equal to "
			+ formatBasisPoints(10000 + int64_t{std::max(0, siege)} * 100) + " of the round number, rounded down (round 5: +"
			+ std::to_string(drumAttack(siege, 5)) + ").";
	if(faction == FactionID::FORTRESS)
		return "Each ordinary physical shot's first qualifying primary hit applies Poison worth " + formatBasisPoints(venomBasisPoints(siege)) + " of actual HP lost per tick, for two normal-turn ticks.";
	return "While the Prism stands, allied Elementals take " + formatBasisPoints(prismBasisPoints(siege))
		+ " less of their spell vulnerability bonus and of the opposing Elemental family's bonus damage.";
}

std::string rider(FactionID faction, int siege)
{
	const auto grant = newHorizonsEquipment::tentRiderGrant(faction, siege);
	if(faction == FactionID::CASTLE)
		return "Removes up to " + std::to_string(newHorizonsEquipment::tentMagicalCleanseLimit(siege)) + " oldest eligible harmful magical effects before treatment.";
	if(faction == FactionID::RAMPART)
		return "Prepares up to " + std::to_string(grant.grovePendingHP) + " HP of surviving-wound healing at the recipient's next normal turn.";
	if(faction == FactionID::TOWER)
		return "Grants a " + std::to_string(grant.wardRemainingHP) + " HP hostile-spell ward until the recipient's next normal turn.";
	if(faction == FactionID::INFERNO)
		return "The next primary melee hit returns " + formatBasisPoints(grant.painReturnBasisPoints) + " of actual HP lost as Fire damage; only the stronger applicable Fire Shield returns damage.";
	if(faction == FactionID::NECROPOLIS)
		return "The pool remaining after surviving wounds gains +25% for restoring original Undead casualties.";
	if(faction == FactionID::DUNGEON)
		return "The next normal turn's first chosen physical strike pierces " + formatBasisPoints(grant.apothecaryBasisPoints) + " of positive remaining Creature Defense.";
	if(faction == FactionID::STRONGHOLD)
		return "The next normal turn's first chosen attack gains " + formatBasisPoints(grant.yurtBasisPoints) + " direct damage, including its innate follow-up strikes.";
	if(faction == FactionID::FORTRESS)
		return "Clears Poison before treatment and grants " + formatBasisPoints(grant.hutReductionBasisPoints) + " Physical Damage Reduction until the next normal turn.";
	return "Grants " + formatBasisPoints(grant.sanctuaryBasisPoints) + " Magic Resistance until the next normal turn, subject to its normal cap.";
}

std::string tent(const CGHeroInstance * hero, FactionID faction, int siege)
{
	const int embalmer = newHorizonsEquipment::embalmerTreatmentPercent(hero, faction);
	const auto pool = [&](int percent, bool living, bool wounded = false)
	{
		const int specialty = newHorizonsEquipment::tentDirectTreatmentPercent(hero, faction, wounded);
		return newHorizonsEquipment::tentRawTreatment(faction, siege, percent, living, specialty);
	};
	std::string result = "Normal direct treatment pool: " + std::to_string(pool(100, false)) + " HP";
	if(faction == FactionID::NECROPOLIS)
		result += " for Undead; " + std::to_string(pool(100, true)) + " HP for living creatures";
	result += ".";
	if(embalmer)
		result += " Includes Embalmer +" + std::to_string(embalmer) + "%.";
	const auto gem = hero ? hero->getDruidSpecialtyRules(newHorizonsHeroes::DruidSpecialtyKind::RESTORATIVE_SORCERESS) : std::nullopt;
	if(gem)
	{
		result += " With surviving wounds: " + std::to_string(pool(100, false, true)) + " HP";
		if(faction == FactionID::NECROPOLIS)
			result += " for Undead; " + std::to_string(pool(100, true, true)) + " HP for living creatures";
		result += " (Restorative Sorceress).";
	}
	result += "\n" + rider(faction, siege);
	result += "\nHeals surviving wounds before restoring original casualties. Final recovery depends on the recipient. Reduced extra turns halve raw treatment and grant no cleansing or rider.";
	return result;
}
}

std::string description(const CArtifact & artifact, const CGHeroInstance * hero)
{
	std::string result = artifact.getDescriptionTranslated();
	const auto faction = artifact.manufacturingFaction();
	if(faction.getNum() < 0 || faction.getNum() >= 9)
		return result;
	const auto machine = artifact.getWarMachine();
	if(machine != CreatureID::AMMO_CART && machine != CreatureID::FIRST_AID_TENT)
		return result;
	const bool isCart = machine == CreatureID::AMMO_CART;
	const int siege = isCart ? newHorizonsCartEffects::cartScaling(hero) : newHorizonsEquipment::tentScaling(hero);
	const auto markers = std::to_string(supportMachineMarkers::startingMarkers(hero, isCart));
	result = artifact.getNameTranslated() + ". ";
	result += isCart
		? "Supplies unlimited ordinary ammunition while it stands. Battlefield unit with " + markers
			+ " hit markers; its faction effect ends when it is destroyed."
		: "Treats one eligible ally. Battlefield unit with " + markers + " hit markers, Initiative "
			+ std::to_string(newHorizonsQuartermaster::tentInitiative(hero, 5)) + ", one normal turn per round.";
	result += "\n\nEffective Supply: " + std::to_string(siege) + ".\n";
	result += isCart ? cart(faction, siege) : tent(hero, faction, siege);
	return result;
}

const CArtifact * deployedTentVariant(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	if(!unit.isFirstAidTent() && !unit.isAmmoCart())
		return nullptr;
	const auto * hero = battle.battleGetFightingHero(unit.unitSide());
	const auto slot = unit.isFirstAidTent() ? ArtifactPosition::MACH3 : ArtifactPosition::MACH2;
	const auto * equipped = hero ? hero->getArt(slot) : nullptr;
	const auto * variant = equipped ? equipped->getType() : nullptr;
	return variant && variant->hasCreatureIcons() ? variant : nullptr;
}

int32_t unitIconIndex(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	const auto * variant = deployedTentVariant(battle, unit);
	return variant ? variant->getCreatureIconIndex() : unit.creatureIconIndex();
}
}
