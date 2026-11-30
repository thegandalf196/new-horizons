/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "SupportEquipmentPresentation.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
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
		return "Adds " + formatBasisPoints(wagonBasisPoints(siege)) + " of each machine's Siege-zero base to Ballista damage, Catapult structural damage and direct Tent treatment, including imported Tents. Repairs and Tent riders receive no addition.";
	if(faction == FactionID::RAMPART)
		return "The first eligible physical shot each round gains +" + std::to_string(quiverLuck(siege)) + " Luck.";
	if(faction == FactionID::TOWER)
		return "The first accepted paid hero spell each round refunds up to " + std::to_string(capacitorLimit(siege)) + " Mana, limited to half the net amount spent after other refunds.";
	if(faction == FactionID::INFERNO)
		return "Each chosen creature attack's first direct primary hit adds " + formatBasisPoints(hellforgeBasisPoints(siege)) + " of actual HP lost as Fire damage.";
	if(faction == FactionID::NECROPOLIS)
		return "The first defeat of each original enemy stack temporarily restores a surviving Undead ally by up to " + formatBasisPoints(reliquaryBasisPoints(siege)) + " of that enemy's original HP.";
	if(faction == FactionID::DUNGEON)
		return "Eligible ranged attacks pierce " + formatBasisPoints(obeliskBasisPoints(siege)) + " of positive remaining Creature Defense.";
	if(faction == FactionID::STRONGHOLD)
		return "Allied creatures gain +" + std::to_string(drumInitiative(siege)) + " Initiative in round one.";
	if(faction == FactionID::FORTRESS)
		return "Each ordinary physical shot's first qualifying primary hit applies Poison worth " + formatBasisPoints(venomBasisPoints(siege)) + " of actual HP lost per tick, for two normal-turn ticks.";
	return "Allied creatures gain " + formatBasisPoints(prismBasisPoints(siege)) + " Magical Damage Reduction, subject to its normal cap.";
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
	const bool supply = newHorizonsCartEffects::equipped(hero, FactionID::CASTLE);
	const int embalmer = newHorizonsEquipment::embalmerTreatmentPercent(hero, faction);
	const auto pool = [&](int percent, bool living, bool wounded = false)
	{
		const int specialty = newHorizonsEquipment::tentDirectTreatmentPercent(hero, faction, wounded);
		return newHorizonsEquipment::tentRawTreatment(faction, siege, percent, supply, living, specialty);
	};
	std::string result = "Normal direct treatment pool: " + std::to_string(pool(100, false)) + " HP";
	if(faction == FactionID::NECROPOLIS)
		result += " for Undead; " + std::to_string(pool(100, true)) + " HP for living creatures";
	result += ".";
	if(supply)
		result += " Includes the equipped Royal Supply Wagon's addition.";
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
	if(newHorizonsQuartermaster::hasPerk(hero, newHorizonsQuartermaster::Perk::BattlefieldMedic))
		result += " Battlefield Medic adds 50% to the pool remaining after surviving wounds (additive with Pavilion's Undead bonus).";
	if(newHorizonsQuartermaster::hasPerk(hero, newHorizonsQuartermaster::Perk::Triage))
	{
		result += "\nTriage: " + std::to_string(pool(50, false)) + " HP direct pool for a second eligible injured ally";
		if(faction == FactionID::NECROPOLIS)
			result += " (Undead), or " + std::to_string(pool(50, true)) + " HP for living creatures";
		if(gem)
		{
			result += "; with surviving wounds " + std::to_string(pool(50, false, true)) + " HP";
			if(faction == FactionID::NECROPOLIS)
				result += " for Undead or " + std::to_string(pool(50, true, true)) + " HP for living creatures";
		}
		result += "; normal cleansing and rider apply.";
	}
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
	const int siege = newHorizonsCartEffects::cartScaling(hero);
	result = artifact.getNameTranslated() + ". ";
	result += machine == CreatureID::AMMO_CART
		? "Supplies unlimited ordinary ammunition. Passive equipment with no battlefield unit."
		: "Treats one eligible ally. Destructible Tent: " + std::to_string(newHorizonsQuartermaster::tentMaxHealth(hero, 250))
			+ " HP, Initiative " + std::to_string(newHorizonsQuartermaster::tentInitiative(hero, 5)) + ", one normal turn per round.";
	result += "\n\nCurrent Supply: " + std::to_string(siege) + ".\n";
	result += machine == CreatureID::AMMO_CART ? cart(faction, siege) : tent(hero, faction, newHorizonsEquipment::tentScaling(hero));
	return result;
}

const CArtifact * deployedTentVariant(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	if(!unit.isFirstAidTent())
		return nullptr;
	const auto * hero = battle.battleGetFightingHero(unit.unitSide());
	const auto * equipped = hero ? hero->getArt(ArtifactPosition::MACH3) : nullptr;
	const auto * variant = equipped ? equipped->getType() : nullptr;
	return variant && variant->hasCreatureIcons() ? variant : nullptr;
}

int32_t unitIconIndex(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	const auto * variant = deployedTentVariant(battle, unit);
	return variant ? variant->getCreatureIconIndex() : unit.creatureIconIndex();
}
}
