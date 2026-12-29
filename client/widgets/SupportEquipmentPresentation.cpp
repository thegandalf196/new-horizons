/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "SupportEquipmentPresentation.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/SupportMachineMarkers.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/tentActions/TentActionRules.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/entities/artifact/ArtifactPopupText.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/hero/HomelandRegalia.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/texts/CGeneralTextHandler.h"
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
		return "While the Quiver stands, Wood Elves and Grand Elves gain Force Arrow: ranged attacks ignore 50% of Creature Defense, and after the full volley have a "
			+ formatBasisPoints(forceArrowChanceBasisPoints(siege))
			+ " chance to push the surviving target up to 3 hexes away and stun it, costing its next Creature Activation, including Morale or Second Wind.";
	if(faction == FactionID::TOWER)
		return "While the Capacitor stands, each landed Mage or Arch Mage shot lets later magical hits ignore " + formatBasisPoints(capacitorShredBasisPoints(siege))
			+ " of its target's Magic Resistance until combat ends, up to 15 percentage points in total.";
	if(faction == FactionID::INFERNO)
		return "While the Hellforge stands, Gog and Magog shots ignite the primary target's hex. If that stack ends its next turn on the burning hex, it takes "
			+ formatBasisPoints(hellforgeBasisPoints(siege)) + " of the HP removed by the shot as Fire damage.";
	if(faction == FactionID::NECROPOLIS)
		return "While the Reliquary stands, each enemy creature killed adds a soul. The hero gains 1 Spell Power for every "
			+ std::to_string(SOULS_PER_SPELL_POWER) + " souls, each soul counting for "
			+ formatBasisPoints(10000 + int64_t{std::max(0, siege)} * 10000 / 60) + ", up to "
			+ formatBasisPoints(5000 + int64_t{std::max(0, siege)} * 10000 / 120)
			+ " of battle-start Spell Power, rounded up. The bonus is lost when the Reliquary is destroyed.";
	if(faction == FactionID::DUNGEON)
		return "While the Obelisk stands, Medusae and Medusa Queens replace their shot with a ranged gaze that uses no ammunition, ignores distance penalty, still takes obstacle penalty, and has a "
			+ formatBasisPoints(obeliskGazeChanceBasisPoints(siege)) + " chance to petrify.";
	if(faction == FactionID::STRONGHOLD)
		return "While the Drum stands, allied creatures gain Attack equal to "
			+ formatBasisPoints(10000 + int64_t{std::max(0, siege)} * 100) + " of the round number, rounded down (round 5: +"
			+ std::to_string(drumAttack(siege, 5)) + ").";
	if(faction == FactionID::FORTRESS)
		return "While the Cauldron stands, Lizardman and Lizard Warrior ranged attacks Poison a susceptible target for two normal turns. Each tick deals "
			+ formatBasisPoints(venomBasisPoints(siege)) + " of the HP removed by the shot.";
	return "While the Prism stands, allied Elementals take " + formatBasisPoints(prismBasisPoints(siege))
		+ " less of their spell vulnerability bonus and of the opposing Elemental family's bonus damage.";
}

std::string tent(const CGHeroInstance * hero, FactionID faction, int siege)
{
	using namespace tentActions;
	const int percent = 100 + newHorizonsEquipment::tentDirectTreatmentPercent(hero, faction, false);
	const int embalmer = newHorizonsEquipment::embalmerTreatmentPercent(hero, faction);
	const auto hp = [&](int64_t base) { return std::to_string(scalePercent(base, percent)); };
	std::string result;
	switch(kindOf(faction))
	{
	case Kind::HOSPITALLER:
		result = "Treats one surviving friendly living stack for " + hp(hospitallerTreatment(siege)) + " HP.";
		break;
	case Kind::GROVE_SANCTUARY:
		result = "Treats friendly stacks in a 1-hex radius for up to " + hp(grovePerStack(siege))
			+ " HP each from a shared pool of " + hp(grovePool(siege)) + " HP, redistributing unused shares.";
		break;
	case Kind::ARCANE_WARD:
		result = "Removes the oldest harmful spell effect from one ally and returns "
			+ std::to_string(arcaneWardMana(siege)) + " Mana to its hero, up to maximum Mana. Requires an effect to remove.";
		break;
	case Kind::PAIN_ALTAR:
		result = "Sacrifices HP from one original friendly living stack to restore another friendly stack for up to "
			+ hp(painAltarBudget(siege)) + " HP. The donor loses 2 HP per 3 HP actually restored, rounded up, keeping at least 1 HP.";
		break;
	case Kind::EMBALMERS_PAVILION:
		result = "Releases toxic fumes in a 1-hex radius affecting both sides: restores Undead for "
			+ hp(embalmerFumes(siege)) + " HP and deals " + std::to_string(embalmerFumes(siege))
			+ " fixed damage to living stacks, ignoring Defense and every Resistance.";
		if(embalmer)
			result += " Includes Embalmer +" + std::to_string(embalmer) + "% on Undead recovery.";
		break;
	case Kind::SHADOW_APOTHECARY:
	{
		const int range = shadowApothecaryRange(siege);
		result = "Treats one friendly stack for " + hp(shadowApothecaryTreatment(siege))
			+ " HP and may relocate it up to " + std::to_string(range) + (range == 1 ? " hex" : " hexes")
			+ " onto a free legal hex, not across siege walls.";
		break;
	}
	case Kind::WITCH_HUT:
		result = "Treats one ally for " + hp(witchHutTreatment(siege)) + " HP and casts a random Regeneration, Hydra's Vitality or Vampirism it lacks, at Basic with "
			+ std::to_string(witchHutSpellPower(siege)) + " Spell Power.";
		break;
	case Kind::SHAMAN_TONIC:
		result = "Gives one ally a tonic: its first melee attack on its next turn restores "
			+ formatBasisPoints(scalePercent(yurtTonicBasisPoints(siege), percent)) + " of the HP it removes, up to "
			+ hp(yurtTonicCap(siege)) + " HP.";
		break;
	case Kind::ELEMENTAL_SANCTUARY:
		result = "Treats one selected friendly Elemental stack for " + hp(elementalSanctuaryPrimary(siege))
			+ " HP and automatically divides " + hp(elementalSanctuarySecondary(siege))
			+ " HP among all other injured friendly Elementals except the opposing family.";
		break;
	default:
		break;
	}
	if(kindOf(faction) != Kind::ARCANE_WARD)
		result += "\nRestored HP heals surviving wounds first, then restores fallen creatures.";
	result += "\nReduced extra turns halve these values.";
	return result;
}
}

std::string description(const CArtifact & artifact, const CGHeroInstance * hero)
{
	std::string result = artifact.getDescriptionTranslated();
	if(hero && artifact.hasBonusOfType(BonusType::HOMELAND_REGALIA))
		if(const auto effect = homelandRegalia::effectTextID(*hero); !effect.empty())
			return result + "\n\n" + LIBRARY->generaltexth->translate(effect);
	const auto faction = artifact.manufacturingFaction();
	if(faction.getNum() < 0 || faction.getNum() >= 9)
		return result;
	const auto machine = artifact.getWarMachine();
	if(machine != CreatureID::AMMO_CART && machine != CreatureID::FIRST_AID_TENT)
		return result;
	const bool isCart = machine == CreatureID::AMMO_CART;
	const int siege = isCart ? newHorizonsCartEffects::cartScaling(hero) : newHorizonsEquipment::tentScaling(hero);
	const auto markers = std::to_string(supportMachineMarkers::startingMarkers(hero, isCart));
	result = isCart
		? "Faction support machine with " + markers
			+ " hit markers; its effect ends when it is destroyed."
		: "Faction First Aid Tent. Battlefield unit with " + markers + " hit markers, Initiative "
			+ std::to_string(newHorizonsQuartermaster::tentInitiative(hero, 5)) + ", one normal turn per round.";
	result += "\n\nEffective Supply: " + std::to_string(siege) + ".\n";
	result += isCart ? cart(faction, siege) : tent(hero, faction, siege);
	return result;
}

std::string popupText(const CArtifact & artifact, const CGHeroInstance * hero)
{
	return artifactPopupText::withHeader(artifact, description(artifact, hero));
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
