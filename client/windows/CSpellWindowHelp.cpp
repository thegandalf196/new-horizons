/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CSpellWindow.h"
#include "SpellbookEntryPresentation.h"
#include "InfoWindows.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../battle/BattleInterface.h"
#include "../battle/DoubleCastCue.h"
#include "../widgets/CComponent.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/SpellCostBreakdown.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/HeroAttributeScale.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace
{
const char * spellCostStageTextKey(SpellCostStage::Kind kind)
{
	switch(kind)
	{
		case SpellCostStage::Kind::LISTED_MULTIPLIER: return "new-horizons.spellCost.modifier.listedMultiplier";
		case SpellCostStage::Kind::CHOSEN_SPECIALTY: return "new-horizons.spellCost.modifier.chosenSpecialty";
		case SpellCostStage::Kind::WISDOM: return "new-horizons.spellCost.modifier.wisdom";
		case SpellCostStage::Kind::ADVENTURE_ARTIFACT: return "new-horizons.spellCost.modifier.adventureArtifact";
		case SpellCostStage::Kind::KNIGHTLY_SEQUENCE: return "new-horizons.spellCost.modifier.knightlySequence";
		case SpellCostStage::Kind::SPELL_FAMILIARITY: return "new-horizons.spellCost.modifier.spellFamiliarity";
		case SpellCostStage::Kind::ALLIED_ARMY: return "new-horizons.spellCost.modifier.alliedArmy";
		case SpellCostStage::Kind::ENEMY_ARMY: return "new-horizons.spellCost.modifier.enemyArmy";
		case SpellCostStage::Kind::MINIMUM_COST: return "new-horizons.spellCost.modifier.minimumCost";
		case SpellCostStage::Kind::METAMAGIC_ARCANE_ECONOMY: return "new-horizons.spellCost.modifier.arcaneEconomy";
		case SpellCostStage::Kind::METAMAGIC_SPELLSTORM: return "new-horizons.spellCost.modifier.spellstorm";
		case SpellCostStage::Kind::SORCERESS_OF_ENROTH: return "new-horizons.spellCost.modifier.sorceressOfEnroth";
		case SpellCostStage::Kind::ITEMS: return "new-horizons.spellCost.modifier.items";
		case SpellCostStage::Kind::ENEMY_ITEMS: return "new-horizons.spellCost.modifier.enemyItems";
		case SpellCostStage::Kind::REPEATED_SPELL: return "new-horizons.spellCost.modifier.repeatedSpell";
	}
	return "new-horizons.spellCost.current";
}

bool hasSpellCostBreakdown(const SpellCostBreakdown & breakdown)
{
	return breakdown.listedCost != breakdown.finalCost || !breakdown.stages.empty();
}

std::string spellCostBreakdownText(const SpellCostBreakdown & breakdown)
{
	if(!hasSpellCostBreakdown(breakdown))
		return {};

	MetaString listed = MetaString::createFromTextID("new-horizons.spellCost.listed");
	listed.replaceNumber(breakdown.listedCost);
	MetaString current = MetaString::createFromTextID("new-horizons.spellCost.current");
	current.replaceNumber(breakdown.finalCost);

	std::string result = listed.toString(&GAME->translator()) + "\n" + current.toString(&GAME->translator());
	for(const auto & stage : breakdown.stages)
	{
		MetaString stageText = MetaString::createFromTextID("new-horizons.spellCost.stage");
		stageText.replaceRawString(LIBRARY->generaltexth->translate(spellCostStageTextKey(stage.kind)));
		stageText.replaceNumber(stage.before);
		stageText.replaceNumber(stage.after);
		result += "\n" + stageText.toString(&GAME->translator());
	}
	return result;
}

std::string spellFormulaBreakdownText(const CGHeroInstance & hero, const CSpell & spell,
	const CBattleInfoCallback * battle, int schoolLevel, const newHorizonsMagic::SpellEffectPreview & preview)
{
	const auto & rules = battle && battle->getBattle() ? battle->getBattle()->getMagicRules() : hero.getMagicRules();
	if(!newHorizonsMagic::rulesActive(rules))
		return {};
	const auto formula = newHorizonsMagic::spellDirectDamage(rules, spell.getJsonKey(), true);
	if(!formula)
		return {};
	const int32_t rawPower = std::max(0, hero.getEffectPower(&spell));
	const int32_t spPoints = rawPower / heroAttributes::POWER_STEPS_PER_POINT;
	const int64_t rawTotal = static_cast<int64_t>(formula->base) + static_cast<int64_t>(formula->powerCoefficient) * spPoints;
	std::string out = "Formula: " + std::to_string(formula->base) + " + "
		+ std::to_string(formula->powerCoefficient) + " x SP (" + std::to_string(spPoints) + ") = "
		+ std::to_string(rawTotal) + " base";

	const int32_t schoolCoeff = rules.Struct().contains("schoolRankPowerCoefficientPercent")
		&& rules["schoolRankPowerCoefficientPercent"].isVector()
		&& schoolLevel >= 0 && schoolLevel < static_cast<int>(rules["schoolRankPowerCoefficientPercent"].Vector().size())
		? static_cast<int32_t>(rules["schoolRankPowerCoefficientPercent"].Vector()[schoolLevel].Integer())
		: 100;
	const int32_t spellcraftPct = rules.Struct().contains("spellcraftEfficiencyPercent")
		&& rules["spellcraftEfficiencyPercent"].isVector()
		&& schoolLevel >= 0 && schoolLevel < static_cast<int>(rules["spellcraftEfficiencyPercent"].Vector().size())
		? static_cast<int32_t>(rules["spellcraftEfficiencyPercent"].Vector()[schoolLevel].Integer()) - 100
		: 0;
	const int32_t empowerPct = newHorizonsMagic::empowerSpellBonusPercent(rules, &hero, spell.getId());
	const int32_t specialtyPct = hero.getDamageSpellSpecialtyBonusPercent(spell.getId());
	const int32_t hlPct = newHorizonsHeroes::hardLeadership::active(hero)
		? newHorizonsMagic::hardLeadershipDamageSpellPercent(rules)
		: 100;

	const char * rankName = "None";
	if(schoolLevel == 1) rankName = "Basic";
	else if(schoolLevel == 2) rankName = "Advanced";
	else if(schoolLevel >= 3) rankName = "Expert";

	out += "\n  School (" + std::string(rankName) + "): " + std::to_string(schoolCoeff) + "% SP part";
	if(spellcraftPct != 0)
		out += "\n  Spellcraft: +" + std::to_string(spellcraftPct) + "% SP part";
	if(empowerPct != 0)
		out += "\n  Empower: +" + std::to_string(empowerPct) + "%";
	if(specialtyPct != 0)
		out += "\n  Specialty: +" + std::to_string(specialtyPct) + "%";
	if(hlPct != 100)
		out += "\n  Hard Leadership: x" + std::to_string(hlPct) + "%";
	if(preview.primary && preview.primary->scale == 1)
		out += "\n  Final: " + std::to_string(preview.primary->value) + " dmg";
	return out;
}
}

void CSpellWindow::SpellArea::showPopupWindow(const Point & cursorPosition)
{
	if(mySpell)
	{
		const auto breakdown = refreshReadout();
		const auto element = spellbookPresentation::elementLine(mySpell->getDamageElement(), GAME->translator());
		const std::string mrBypassLine = mySpell->ignoresMagicResistance() ? "\nBypasses Magic Resistance." : "";
		const auto heading = spellbookPresentation::levelAndSchools(owner->spellLevels.at(mySpell->getId()),
			schoolLevel, owner->spellSchools.at(mySpell->getId()), GAME->translator())
			+ (element.empty() ? std::string() : "  |  " + element)
			+ mrBypassLine;
		const auto battle = owner->myInt->battleInt ? owner->myInt->battleInt->getBattle() : nullptr;
		const auto army = spellbookPresentation::heavenlyGaleArmyPreview(*owner->myHero, *mySpell, battle.get());
		const auto currentEffect = army ? spellbookPresentation::armyEffectDetail(*army, GAME->translator())
			: spellbookPresentation::effectDetail(effectPreview, GAME->translator());
		const auto currentCost = army ? "Mana: " + std::to_string(army->manaCost) : spellbookPresentation::costLine(breakdown, GAME->translator(),
				[](const std::string &) { return 0; });
		const auto formulaBlock = army ? std::string()
			: spellFormulaBreakdownText(*owner->myHero, *mySpell, battle.get(), schoolLevel, effectPreview);

		std::string requirements;
		if(schoolLocked)
			requirements += "\n\n" + schoolRequirementText;
		if(divineMandateLocked)
			requirements += "\n\n" + divineMandateRequirementText;
		if(doubleCastLocked)
			requirements += "\n\n" + doubleCastCue::differentSpellHelp(mySpell->id);
		const auto followup = doubleCastLocked ? std::string() : owner->spellActionOpportunityText(mySpell->id);
		const auto followupInfo = followup.empty() ? std::string() : "\n\n" + followup;
		std::string costInfo;
		if(!army && newHorizonsMagic::rulesActive(owner->myHero->getMagicRules()))
		{
			costInfo = spellCostBreakdownText(breakdown);
			if(!costInfo.empty())
				costInfo = "\n\n" + costInfo;
		}
		const auto fullDescription = army
			? "Protect the friendly army from physical ranged projectiles, including siege shots. "
				"Melee attacks, spells, magical beams and explosions are unaffected."
			: newHorizonsMagic::spellDescriptionForHero(owner->myHero, mySpell, schoolLevel);
		const auto summary = army ? std::string() : newHorizonsMagic::spellSummaryForHero(owner->myHero, mySpell, schoolLevel);
		const auto description = !formulaBlock.empty() && !summary.empty()
			? summary
			: (summary.empty() || summary == fullDescription ? fullDescription : summary + "\n\n" + fullDescription);
		const auto statusLine = currentCost + (army ? "\n" : "  |  ") + currentEffect;
		CRClickPopup::createAndPush(heading + "\n\n" + description
			+ (formulaBlock.empty() ? std::string() : "\n\n" + formulaBlock)
			+ "\n\n" + statusLine
			+ costInfo + requirements + followupInfo,
			std::make_shared<CComponent>(ComponentType::SPELL, mySpell->id));
	}
}
