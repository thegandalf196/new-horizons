/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TentStatusPresentation.h"
#include "../widgets/SupportEquipmentPresentation.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/CreatureAbilityChance.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/FirstAidTreatment.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/NewHorizonsSupportEquipment.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include "../../lib/battle/SupportMachineMarkers.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/battle/tentActions/TentActionPlan.h"
#include "../../lib/battle/tentActions/TentMultiTargetPlan.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/texts/PercentageFormatting.h"

namespace tentStatusPresentation
{
namespace
{
using TextOperations::formatBasisPoints;

std::string actionValue(const tentActions::Context & context)
{
	using namespace tentActions;
	const auto percent = scalePercent(100 + newHorizonsEquipment::tentDirectTreatmentPercent(
		context.hero, context.faction, false), context.outputPercent);
	const auto hp = [&](int64_t base) { return std::to_string(scalePercent(base, percent)); };
	switch(context.kind)
	{
	case Kind::HOSPITALLER:
		return "Treats " + hp(hospitallerTreatment(context.supply)) + " HP";
	case Kind::GROVE_SANCTUARY:
		return "Area " + hp(grovePerStack(context.supply)) + " / stack · " + hp(grovePool(context.supply)) + " pool";
	case Kind::ARCANE_WARD:
		return "Cleanse 1 · +" + std::to_string(scalePercent(arcaneWardMana(context.supply), context.outputPercent)) + " Mana";
	case Kind::PAIN_ALTAR:
		return "Sacrifice 2:3 · up to " + hp(painAltarBudget(context.supply)) + " HP";
	case Kind::EMBALMERS_PAVILION:
		return "Fumes: +" + hp(embalmerFumes(context.supply)) + " Undead / "
			+ std::to_string(scalePercent(embalmerFumes(context.supply), context.outputPercent)) + " dmg";
	case Kind::SHADOW_APOTHECARY:
	{
		const int range = effectiveApothecaryRange(context);
		return "Treats " + hp(shadowApothecaryTreatment(context.supply)) + " HP · move " + std::to_string(range);
	}
	case Kind::WITCH_HUT:
		return "Treats " + hp(witchHutTreatment(context.supply)) + " HP · buff "
			+ std::to_string(scalePercent(witchHutSpellPower(context.supply), context.outputPercent)) + " SP";
	case Kind::SHAMAN_TONIC:
		return "Tonic " + formatBasisPoints(scalePercent(yurtTonicBasisPoints(context.supply), percent))
			+ " · up to " + hp(yurtTonicCap(context.supply)) + " HP";
	case Kind::ELEMENTAL_SANCTUARY:
		return "Elemental " + hp(elementalSanctuaryPrimary(context.supply)) + " + "
			+ hp(elementalSanctuarySecondary(context.supply)) + " split";
	default:
		break;
	}
	const auto pool = newHorizonsEquipment::typedTentOutput(context.hero, context.outputPercent, true,
		nullptr, context.battle);
	return "Treats " + std::to_string(pool.value_or(0)) + " HP";
}

std::string tonicText(const battle::TentRiderState & tonic)
{
	return "Tonic " + formatBasisPoints(tonic.tonicBasisPoints) + " · up to " + std::to_string(tonic.tonicCapHP) + " HP";
}

/// The hero or the creature whose bonuses raise the chance.
std::string chanceText(const IBonusBearer * bearer, int basisPoints)
{
	return formatBasisPoints(bearer ? creatureAbilityChance::effectiveBasisPoints(*bearer, basisPoints) : basisPoints);
}

std::string cartSummary(const CBattleInfoCallback & battle, const CGHeroInstance * hero, BattleSide side, FactionID faction, int siege)
{
	using namespace newHorizonsCartEffects;
	if(faction == FactionID::CASTLE)
		return "Allies +" + std::to_string(wagonSpeed(siege)) + " Speed & Initiative (once)";
	if(faction == FactionID::RAMPART)
		return "Elves ignore 50% Def · " + chanceText(hero, forceArrowChanceBasisPoints(siege)) + " push & stun";
	if(faction == FactionID::TOWER)
		return "Mages shred " + formatBasisPoints(capacitorShredBasisPoints(siege)) + " Magic Res per shot";
	if(faction == FactionID::INFERNO)
		return "Gogs ignite hex · " + formatBasisPoints(hellforgeBasisPoints(siege)) + " Fire burn";
	if(faction == FactionID::NECROPOLIS)
	{
		const int bonus = hero ? reliquarySpellPower(battle, *hero) : 0;
		const int souls = battle.getBattle() ? battle.getBattle()->getCartEffectState(side).reliquarySouls : 0;
		const auto capPct = formatBasisPoints(5000 + int64_t{std::max(0, siege)} * 10000 / 120);
		return souls > 0
			? std::to_string(souls) + " souls · +" + std::to_string(bonus) + " SP (cap +" + capPct + ")"
			: "Enemy kills grant +SP (cap +" + capPct + ")";
	}
	if(faction == FactionID::DUNGEON)
		return "Medusae ranged gaze · " + chanceText(hero, obeliskGazeChanceBasisPoints(siege)) + " petrify";
	if(faction == FactionID::STRONGHOLD)
		return "Allies +Attack each round (rd 5: +" + std::to_string(drumAttack(siege, 5)) + ")";
	if(faction == FactionID::FORTRESS)
		return "Lizardmen Poison 2 turns (" + formatBasisPoints(venomBasisPoints(siege)) + " / tick)";
	return "Elementals -" + formatBasisPoints(prismBasisPoints(siege)) + " vuln & opposing dmg";
}

std::optional<std::string> cartBenefitSummary(const CBattleInfoCallback & battle, const battle::Unit & unit, FactionID faction, int siege)
{
	using namespace newHorizonsCartEffects;
	if(unit.hasBonusOfType(BonusType::SIEGE_WEAPON))
		return std::nullopt;
	if(faction == FactionID::CASTLE)
		return "Royal Supply Wagon: +" + std::to_string(wagonSpeed(siege)) + " Speed & Initiative";
	if(faction == FactionID::RAMPART && quiverShooter(unit))
		return "Force Arrow: ignore 50% Def · " + chanceText(&unit, forceArrowChanceBasisPoints(siege)) + " push & stun";
	if(faction == FactionID::TOWER && capacitorShooter(unit))
		return "Arcane Capacitor: shots shred " + formatBasisPoints(capacitorShredBasisPoints(siege)) + " Magic Res";
	if(faction == FactionID::INFERNO && hellforgeShooter(unit))
		return "Hellforge: shots ignite hex (" + formatBasisPoints(hellforgeBasisPoints(siege)) + " Fire burn)";
	if(faction == FactionID::DUNGEON && obeliskShooter(unit))
		return "Umbral Gaze: ranged, no range penalty, " + chanceText(&unit, obeliskGazeChanceBasisPoints(siege)) + " petrify";
	if(faction == FactionID::STRONGHOLD)
	{
		const int round = std::max(0, battle.battleGetRound());
		const int bonus = drumAttack(siege, round);
		return bonus > 0
			? "Muster Drum: +" + std::to_string(bonus) + " Attack (round " + std::to_string(round) + ")"
			: "Muster Drum: +Attack each round";
	}
	if(faction == FactionID::FORTRESS && venomShooter(unit))
		return "Venom Cauldron: shots Poison 2 turns (" + formatBasisPoints(venomBasisPoints(siege)) + " / tick)";
	if(faction == FactionID::CONFLUX && prismElemental(unit))
		return "Elemental Prism: -" + formatBasisPoints(prismBasisPoints(siege)) + " vuln & opposing dmg";
	return std::nullopt;
}

void appendBloodrageRow(const CBattleInfoCallback & battle, const battle::Unit & unit, std::vector<Row> & result)
{
	if(unit.hasBonusOfType(BonusType::SIEGE_WEAPON))
		return;
	const int bloodragePct = battle.battleGetBloodrageDamagePercent(&unit);
	if(bloodragePct <= 0)
		return;
	const auto * state = battle.getBattle();
	const auto side = unit.unitSide();
	const int sidePct = state ? state->getBloodrageDamagePercent(side) : bloodragePct;
	const int capPct = state ? state->getBloodrageCapPercent(side) : bloodragePct;
	const int personalPct = std::max(0, bloodragePct - sidePct);
	std::string icon = "NH_bloodrage_rankart_v2_basic_small.png";
	if(const auto * hero = battle.battleGetFightingHero(side); hero && LIBRARY && LIBRARY->skillh)
	{
		for(const auto & skill : LIBRARY->skillh->objects)
			if(skill && skill->getCombatStatusProvider() == CSkill::CombatStatusProvider::BLOODRAGE_DAMAGE)
			{
				const int rank = std::clamp(hero->getPerkSkillRank(skill->getJsonKey()), 1, 3);
				icon = skill->at(rank).iconSmall;
				break;
			}
	}
	std::string help = "{Bloodrage}\n\nThis stack currently deals +" + std::to_string(bloodragePct)
		+ "% attack and retaliation damage from Bloodrage";
	if(personalPct > 0)
		help += " (+" + std::to_string(sidePct) + "% army Bloodrage, +" + std::to_string(personalPct) + "% Rage Through Pain)";
	help += capPct > 0 ? ", up to the +" + std::to_string(capPct) + "% cap." : ".";
	result.push_back({"Bloodrage: +" + std::to_string(bloodragePct) + "% damage", icon, std::move(help)});
}
}

std::vector<Row> rows(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	std::vector<Row> result;
	if(const auto context = tentActions::context(battle, &unit))
	{
		if(const auto * variant = newHorizonsEquipment::deployedMachineVariant(context->hero, unit))
			result.push_back({actionValue(*context), variant->getCreatureIconSmall(),
				supportEquipmentPresentation::popupText(*variant, context->hero)});
	}
	else if(unit.isAmmoCart())
	{
		const auto * hero = battle.battleGetFightingHero(unit.unitSide());
		if(const auto * variant = newHorizonsEquipment::deployedMachineVariant(hero, unit))
		{
			const auto faction = variant->manufacturingFaction();
			if(faction.getNum() >= 0 && faction.getNum() < 9)
			{
				const int siege = newHorizonsCartEffects::cartScaling(hero);
				result.push_back({cartSummary(battle, hero, unit.unitSide(), faction, siege), variant->getCreatureIconSmall(),
					supportEquipmentPresentation::popupText(*variant, hero)});
			}
		}
	}
	else if(const auto * hero = newHorizonsCartEffects::commander(battle, &unit))
	{
		const auto faction = newHorizonsCartEffects::activeFaction(hero);
		if(faction.getNum() >= 0 && faction.getNum() < 9 && newHorizonsCartEffects::equipped(battle, hero, faction))
		{
			const int siege = newHorizonsCartEffects::cartScaling(hero);
			if(auto summary = cartBenefitSummary(battle, unit, faction, siege))
			{
				const auto * equipped = hero->getArt(ArtifactPosition::MACH2);
				const auto * variant = equipped ? equipped->getType() : nullptr;
				result.push_back({std::move(*summary), variant ? variant->getCreatureIconSmall() : std::string(),
					variant ? supportEquipmentPresentation::popupText(*variant, hero) : std::string()});
			}
		}
	}
	appendBloodrageRow(battle, unit, result);
	const auto & tonic = newHorizonsEquipment::tentRiders(unit);
	if(!tonic.empty())
		result.push_back({tonicText(tonic) + (tonic.tonicArmed ? " (this turn)" : ""), {},
			"{Shaman's Yurt tonic}\n\nThis stack's first melee attack on its next turn restores "
				+ formatBasisPoints(tonic.tonicBasisPoints) + " of the HP it removes, up to "
				+ std::to_string(tonic.tonicCapHP)
				+ " HP: surviving wounds first, then fallen creatures. The tonic is used up after that turn."});
	return result;
}
}
