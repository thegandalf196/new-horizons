/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleWindow.h"
#include "BattleInterface.h"
#include "HeroInfoWindow.h"
#include "NewHorizonsOrderPresentation.h"
#include "PassiveFactionSkillPresentation.h"
#include "CurrentFactionSkillPresentation.h"
#include "DoubleCastCue.h"
#include "../GameInstance.h"
#include "../../lib/texts/MetaString.h"
#include "../windows/InfoWindows.h"
#include "../../lib/CSkillHandler.h"
#include "../../lib/CConfigHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/NewHorizonsStaffbreaker.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace
{
constexpr auto STAFFBREAKER_ICON = "newHorizons/heroSpecialties/YogStaffbreaker/icon-32.png";

std::vector<const CSkill *> appendCurrentFactionStatuses(const CGHeroInstance & hero,
	const CBattleInfoCallback & battle, BattleSide side, std::vector<CombatStatusEntry> & entries)
{
	using namespace passiveFactionSkillPresentation;
	std::vector<const CSkill *> displayed;
	for(const auto & skill : LIBRARY->skillh->objects)
	{
		if(!skill)
			continue;
		const int rank = hero.getPerkSkillRank(skill->getJsonKey());
		if(rank <= 0)
			continue;
		std::optional<SkillStatusText> readout;
		switch(currentSkill(skill->getJsonKey()))
		{
			case CurrentSkill::METAMAGIC:
				readout = metamagic(hero);
				break;
			case CurrentSkill::CONSECRATED_ARMS:
				if(consecratedArms::enabled(hero.getPerkState().getRules()))
					readout = divineMandate(hero, battle, side);
				break;
			case CurrentSkill::NONE:
				break;
		}
		if(!readout)
			continue;
		entries.push_back({skill->at(std::clamp(rank, 1, 3)).iconSmall, skill->getNameTranslated(),
			readout->value, CInfoWindow::genText(skill->getNameTranslated(), readout->details)});
		displayed.push_back(skill.get());
	}
	return displayed;
}

/// Yog's Staffbreaker stacks: count, value per stack and the total his next Order captures.
void appendStaffbreakerStatus(const CBattleInfoCallback & battle, BattleSide side, std::vector<CombatStatusEntry> & entries)
{
	const auto current = newHorizonsStaffbreaker::readout(battle, side);
	if(!current)
		return;
	const auto name = MetaString::createFromTextID("new-horizons.heroSpecialty.staffbreaker.name").toString(&GAME->translator());
	MetaString details = MetaString::createFromTextID("new-horizons.heroSpecialty.staffbreaker.status");
	details.replaceNumber(current->stacks);
	details.replaceNumber(current->maximumStacks);
	details.replaceNumber(current->percentPerStack);
	details.replaceNumber(current->totalPercent());
	// Keep stacks/cap and the total legible in the compact value column.
	const auto value = std::to_string(current->stacks) + "/" + std::to_string(current->maximumStacks)
		+ " +" + std::to_string(current->totalPercent()) + "%";
	entries.push_back({STAFFBREAKER_ICON, name, value,
		CInfoWindow::genText(name, details.toString(&GAME->translator()))});
}

void appendSoulReliquaryStatus(const CGHeroInstance & hero, const CBattleInfoCallback & battle,
	BattleSide side, std::vector<CombatStatusEntry> & entries)
{
	if(!newHorizonsCartEffects::equipped(battle, &hero, FactionID::NECROPOLIS))
		return;
	const int bonus = newHorizonsCartEffects::reliquarySpellPower(battle, hero);
	const auto & state = battle.getBattle()->getCartEffectState(side);
	const int supply = newHorizonsCartEffects::cartScaling(&hero);
	const int cap = newHorizonsCartEffects::reliquaryMaximumSpellPower(state.reliquaryBaseSpellPower, supply);
	const auto * equipped = hero.getArt(ArtifactPosition::MACH2);
	const auto * variant = equipped ? equipped->getType() : nullptr;
	const std::string name = variant ? variant->getNameTranslated() : "Soul Reliquary";
	const std::string details = "Harvested souls: " + std::to_string(state.reliquarySouls)
		+ "\nSpell Power bonus: +" + std::to_string(bonus) + " (cap +" + std::to_string(cap) + ")"
		+ "\n\nThe bonus applies while the Soul Reliquary stands and is lost if it is destroyed.";
	entries.push_back({variant ? variant->getCreatureIconSmall() : std::string(), name,
		"+" + std::to_string(bonus) + " SP", CInfoWindow::genText(name, details)});
}

std::vector<CombatStatusEntry> heroSkillStatuses(const CGHeroInstance * hero,
	const CBattleInfoCallback * battleCallback, BattleSide side)
{
	std::vector<CombatStatusEntry> entries;
	const auto * battle = battleCallback->getBattle();
	appendStaffbreakerStatus(*battleCallback, side, entries);
	appendSoulReliquaryStatus(*hero, *battleCallback, side, entries);
	if(const auto attunement = passiveFactionSkillPresentation::elementalAttunement(*hero, *battleCallback, side))
		entries.push_back({{}, "Attunement", attunement->value,
			CInfoWindow::genText("Elemental Attunement", attunement->details)});
	if(const auto doubleCast = doubleCastCue::read(*battleCallback, side); doubleCast.available())
	{
		const auto name = MetaString::createFromTextID("new-horizons.doubleCast.name").toString(&GAME->translator());
		entries.push_back({{}, name, doubleCastCue::statusValue(doubleCast),
			CInfoWindow::genText(name, doubleCastCue::statusDetails(doubleCast))});
	}
	const auto currentSkills = appendCurrentFactionStatuses(*hero, *battleCallback, side, entries);
	for(const auto & skill : LIBRARY->skillh->objects)
	{
		if(!skill || std::find(currentSkills.begin(), currentSkills.end(), skill.get()) != currentSkills.end()
			|| skill->getCombatStatusProvider() == CSkill::CombatStatusProvider::NONE)
			continue;
		const int skillRank = hero->getPerkSkillRank(skill->getJsonKey());
		if(skillRank <= 0)
			continue;

		std::string value;
		std::string providerDetails;
		bool replaceProviderDescription = false;
		switch(skill->getCombatStatusProvider())
		{
			case CSkill::CombatStatusProvider::BLOODRAGE_DAMAGE:
			{
				const int cap = battle->getBloodrageCapPercent(side);
				if(cap <= 0)
					continue;
				const int current = std::clamp(battle->getBloodrageDamagePercent(side), 0, cap);
				// Keep current/cap legible in the compact 42 px value column.
				// The localized tooltip carries the fully expanded explanation.
				value = "+" + std::to_string(current) + "/" + std::to_string(cap) + "%";
				break;
			}
			case CSkill::CombatStatusProvider::DIVINE_MANDATE_USES:
			{
				const auto readout = passiveFactionSkillPresentation::divineMandate(*hero, *battleCallback, side);
				if(!readout)
					continue;
				value = readout->value;
				providerDetails = readout->details;
				replaceProviderDescription = readout->replacesProviderDescription;
				break;
			}
			case CSkill::CombatStatusProvider::RESERVED_METAMAGIC_USES:
			case CSkill::CombatStatusProvider::NONE:
				continue;
		}
		const auto description = replaceProviderDescription ? std::string{}
			: skill->getCombatStatusDescriptionTranslated();
		const auto details = providerDetails.empty()
			? (description.empty() ? value : description + "\n\n" + value)
			: (description.empty() ? providerDetails : description + "\n\n" + providerDetails);
		entries.push_back({skill->at(std::clamp(skillRank, 1, 3)).iconSmall,
			skill->getNameTranslated(), value, CInfoWindow::genText(skill->getNameTranslated(), details)});
	}
	return entries;
}

/// Both armies know the stance of the other; its numbers show only while the hero is known.
HeroStanceStatus stanceStatus(const CBattleInfoCallback & battle, BattleSide side)
{
	const auto stance = battle.battleGetStance(side);
	if(stance == HeroCommand::NONE)
		return {};
	const auto label = newHorizonsOrderPresentation::text("badge.stance");
	return {label, newHorizonsOrderPresentation::shortName(stance),
		label + ": " + newHorizonsOrderPresentation::name(stance) + ".",
		newHorizonsOrderPresentation::help(stance, battle.battleGetCommandValues(side, stance))};
}
}

void BattleWindow::refreshHeroBattleStatus(BattleSide side)
{
	const auto battleCallback = owner.getBattle();
	if(!battleCallback)
		return;
	const auto * battle = battleCallback->getBattle();
	if(!battle)
		return;

	std::vector<CombatStatusEntry> entries;

	const auto * visibleHero = battleCallback->battleGetFightingHero(side);

	if(const auto * hero = visibleHero)
	{
		entries = heroSkillStatuses(hero, battleCallback.get(), side);
	}

	const bool showNormalHeroAction = battleCallback->battleUsesHeroCommands()
		&& battle->getSideHero(side) != nullptr;
	const auto actionCounts = showNormalHeroAction
		? battleCallback->battleHeroActionAllowanceCounts(side)
		: HeroActionAllowanceState::Counts{};
	const bool normalHeroActionAvailable = showNormalHeroAction && actionCounts.heroActions > 0;

	const auto stance = stanceStatus(*battleCallback, side);

	const auto panel = side == BattleSide::ATTACKER ? attackerHeroWindow : defenderHeroWindow;
	if(panel)
	{
		if(visibleHero)
		{
			InfoAboutHero info;
			info.initFromHero(visibleHero, InfoAboutHero::EInfoLevel::INBATTLE);
			if(info.details)
				info.details->primskills[PrimarySkill::SPELL_POWER] +=
					newHorizonsCartEffects::reliquarySpellPower(*battleCallback, *visibleHero);
			panel->update(info);
		}
		panel->setBattleStatus(entries, normalHeroActionAvailable, showNormalHeroAction, stance);
	}

	const auto statusArea = side == BattleSide::ATTACKER ? attackerHeroStatus : defenderHeroStatus;
	if(statusArea)
		statusArea->setStatus(entries, normalHeroActionAvailable, showNormalHeroAction, stance);
}

int BattleWindow::heroBattleStatusHeight(BattleSide side) const
{
	if(settings["battle"]["stickyHeroInfoWindows"].Bool())
	{
		const auto panel = side == BattleSide::ATTACKER ? attackerHeroWindow : defenderHeroWindow;
		return panel ? panel->battleStatusHeight() : 0;
	}

	const auto statusArea = side == BattleSide::ATTACKER ? attackerHeroStatus : defenderHeroStatus;
	return statusArea ? statusArea->statusHeight() : 0;
}
