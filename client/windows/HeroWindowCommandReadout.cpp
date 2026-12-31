/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CHeroWindow.h"
#include "CommandPresentation.h"
#include "HeroExperienceBar.h"
#include "HeroReadouts.h"
#include "HeroStatRowLayout.h"
#include "SpellPointPresentation.h"
#include "NewHorizonsPerkHelp.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../CPlayerInterface.h"
#include "../gui/TextAlignment.h"
#include "../render/IRenderHandler.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/StatusBarText.h"
#include "../widgets/TextControls.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/callback/IGameInfoCallback.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/nativeRules/CompiledLeadershipRules.h"
#include <limits>
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"
#include "../../lib/pathfinder/NewHorizonsMovement.h"
#include "../../lib/pathfinder/TurnInfo.h"
#include <boost/algorithm/string/replace.hpp>

void CHeroWindow::refreshCommandPresentation()
{
	refreshHero(isActive());
}

void CHeroWindow::refreshLegacyCommandReadout()
{
	if(leadershipGrowthValue)
		leadershipGrowthValue->disable();
	const bool efficiency = newHorizonsHeroes::usesLeadershipEfficiency(curHero->getCapabilityRules());
	const auto command = curHero->getArmyCommand();
	const bool available = statRowLeadership && (efficiency || command.has_value());
	legacyCommandArea->setEnabled(available);
	legacyLeadershipLabel->setEnabled(available);
	legacyLeadershipImage->setEnabled(available);
	if(available)
	{
		legacyCommandArea->text = commandPresentation::commandHelp(*curHero);
		std::string label;
		if(efficiency)
			label = std::to_string(newHorizonsHeroes::leadershipHeroReadout(*curHero).effectiveLeadership);
		else
		{
			label = LIBRARY->generaltexth->translate("new-horizons.command.value");
			boost::replace_all(label, "%COMMAND%", std::to_string(command->effective()));
		}
		legacyCommandArea->hoverText = efficiency ? statusBarText::heading(legacyCommandArea->text) : label;
		legacyLeadershipLabel->setText(label);
	}
}

void CHeroWindow::refreshCommandReadout()
{
	if(!statRowLeadership)
	{
		hideLeadershipCell();
		return;
	}
	const auto readout = heroReadouts::leadership(*curHero);
	commandValue->setText(readout.value);
	leadershipGrowthValue->setText(readout.growth);
	commandArea->text = readout.help;
	commandArea->hoverText = statusBarText::heading(readout.help);
}

void CHeroWindow::alignAttributeReadouts()
{
	const auto centerGroup = [this](const std::shared_ptr<CLabel> & base,
		const std::shared_ptr<CLabel> & growth, int center, int y)
	{
		const int baseWidth = static_cast<int>(base->getWidth());
		const int growthWidth = static_cast<int>(growth->getWidth());
		const int gap = growthWidth ? 4 : 0;
		const int left = center - (baseWidth + gap + growthWidth) / 2;
		base->moveTo(pos.topLeft() + Point(left + baseWidth / 2, y));
		growth->moveTo(pos.topLeft() + Point(left + baseWidth + gap + growthWidth / 2, y));
	};
	for(size_t i = 0; i < primSkillValues.size(); ++i)
		primSkillValues[i]->moveTo(pos.topLeft() + Point(heroHeaderRow::primaryCenter(i), 80));
	fitStatRow();
	if(commandValue && leadershipGrowthValue && statRowLeadership)
		centerGroup(commandValue, leadershipGrowthValue,
			heroStatRow::textCenter(heroStatRow::LEADERSHIP), heroStatRow::VALUE_Y);
	if(movementValue && movementGrowthValue)
		centerGroup(movementValue, movementGrowthValue,
			heroStatRow::textCenter(heroStatRow::MOVEMENT, statRowLeadership), heroStatRow::VALUE_Y);
}

void CHeroWindow::refreshMiddlePaneReadout()
{
	if(!curHero)
		return;

	// Row 1: Experience
	if(xpProgressBar && expValue)
	{
		const auto readout = heroReadouts::experience(*curHero);
		expValue->setText(readout.value);
		xpProgressBar->setProgress(readout.progress);
		if(expArea)
		{
			expArea->text = readout.help;
			expArea->hoverText = statusBarText::heading(readout.help);
		}
	}

	// Row 2: Leadership
	refreshCommandReadout();

	// Row 2: Mana
	if(manaValue)
	{
		manaValue->setText(spellPointPresentation::readout(curHero->getManaAvailable(),
			curHero->manaLimit(), curHero->getBufferSpellPoints()));
		if(spellPointsArea)
		{
			spellPointsArea->text = spellPointPresentation::tooltip(curHero->getManaAvailable(),
				curHero->manaLimit(), curHero->getBufferSpellPoints());
			spellPointsArea->hoverText = spellPointPresentation::hint(curHero->getManaAvailable(),
				curHero->manaLimit(), curHero->getBufferSpellPoints());
		}
	}

	// Row 2: Mana Regen
	if(manaRegenValue)
	{
		const auto readout = heroReadouts::manaRegeneration(*curHero);
		manaRegenValue->setText(readout.value);
		if(manaRegenArea)
		{
			manaRegenArea->text = readout.help;
			manaRegenArea->hoverText = statusBarText::heading(readout.help);
		}
	}

	refreshMovementReadout();

	// Row 3: Vision
	if(visionValue)
	{
		const auto readout = heroReadouts::vision(*curHero);
		visionValue->setText(readout.value);
		if(visionArea)
		{
			visionArea->text = readout.help;
			visionArea->hoverText = statusBarText::heading(readout.help);
		}
	}
}

void CHeroWindow::refreshMovementReadout()
{
	if(!movementValue)
		return;
	const auto readout = heroReadouts::movement(*curHero);
	movementGrowthValue->setText(readout.growth);
	if(movementDynamicImage)
		movementDynamicImage->setAnimationPath(AnimationPath::builtin(readout.icon), 0);
	if(movementDynamicLabel)
		movementDynamicLabel->setText(readout.label);
	movementValue->setText(readout.value);
	if(movementArea)
	{
		movementArea->text = readout.help;
		movementArea->hoverText = statusBarText::heading(readout.help);
	}
}

void CHeroWindow::addCommandIcon()
{
}

void CHeroWindow::finishHeroLayout()
{
	learnedPerksSummary = std::make_shared<CTextBox>("", Rect(342, 404, 65, 24), 0,
		FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE);
	legacyLeadershipLabel = std::make_shared<CLabel>(438, 408, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "", 65);
	legacySiegeLabel = std::make_shared<CLabel>(534, 408, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "Siege --", 65);
	legacyLeadershipImage = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_hero_leadership_24"), 0, Rect(410, 404, 24, 24));
	legacyCommandArea = std::make_shared<LRClickableAreaWText>(Rect(410, 404, 92, 24), LIBRARY->generaltexth->translate("new-horizons.command.description"));
	legacySiegeImage = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_capability_siege_32"), 0, Rect(506, 404, 24, 24));
	legacyBoneCollectorImage = std::make_shared<CAnimImage>(AnimationPath::builtin("NH_perk_bone_collector"), 0, Rect(314, 404, 24, 24));
	if(newHorizonsLayout)
	{
		configureNewHorizonsLayout();
		learnedPerksSummary->disable();
		legacyLeadershipLabel->disable();
		legacySiegeLabel->disable();
		legacyLeadershipImage->disable();
		legacyCommandArea->disable();
		legacySiegeImage->disable();
		legacyBoneCollectorImage->disable();
	}
}

void CHeroWindow::refreshLegacyReadouts()
{
	// Legacy-sized hero windows do not have the New Horizons ability grid.
	// Keep learned perks visible there as a compact, read-only fallback so a
	// perk never appears to vanish merely because the presentation changed.
	if(learnedPerksSummary)
	{
		if(newHorizonsLayout)
		{
			learnedPerksSummary->disable();
		}
		else
		{
			const auto & perkState = curHero->getPerkState();
			const bool hasPerkRules = newHorizonsHeroes::usesPerkRules(perkState.getRules());
			std::string summary;
			bool hasBoneCollector = false;
			if(hasPerkRules)
			{
				for(const auto & selection : perkState.getSelected())
				{
					const auto skill = newHorizonsPerkHelp::skillDefinition(curHero, selection.skillId);
					const auto perk = newHorizonsPerkHelp::perkDefinition(curHero, selection.skillId, selection.perkId);
					if(skill && perk)
					{
						if(!summary.empty())
							summary += ", ";
						summary += perk->name;
						hasBoneCollector = hasBoneCollector || perk->id == "new-horizons:necromancy.boneCollector";
					}
				}
			}
			refreshLegacyCommandReadout();
			if(const auto siege = curHero->getSiegeCapabilities())
			{
				legacySiegeLabel->setText(curHero->getCapabilityRules()["rulesetVersion"].Integer() >= 3
					? "Siege " + std::to_string(siege->siegeRating) + " (War Machines " + std::to_string(siege->warMachinesRank) + ")"
					: "Siege A" + std::to_string(siege->artilleryRank) + " B" + std::to_string(siege->ballisticsRank)
						+ " F" + std::to_string(siege->firstAidRank));
				legacySiegeLabel->enable();
				legacySiegeImage->enable();
			}
			else
			{
				legacySiegeLabel->disable();
				legacySiegeImage->disable();
			}
			if(summary.empty())
			{
				learnedPerksSummary->setText("");
				learnedPerksSummary->disable();
				legacyBoneCollectorImage->disable();
			}
			else
			{
				learnedPerksSummary->setText(summary);
				learnedPerksSummary->enable();
				if(hasBoneCollector)
					legacyBoneCollectorImage->enable();
				else
					legacyBoneCollectorImage->disable();
			}
		}
	}
}

void CHeroWindow::refreshHeroTooltips()
{
	MetaString expText;
	expText.appendTextID("core.genrltxt.2");
	expText.replaceNumber(curHero->level);
	expText.replaceNumber(LIBRARY->heroh->reqExp(curHero->level + 1));
	expText.replaceNumber(curHero->exp);
	expArea->text = expText.toString(&GAME->translator());

	spellPointsArea->text = spellPointPresentation::tooltip(curHero->getManaAvailable(),
		curHero->manaLimit(), curHero->getBufferSpellPoints());
}
