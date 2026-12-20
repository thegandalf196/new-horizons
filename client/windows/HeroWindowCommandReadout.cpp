/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CHeroWindow.h"
#include "CommandPresentation.h"
#include "HeroExperienceBar.h"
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
			label = std::to_string(newHorizonsHeroes::leadershipHeroReadout(*curHero).baseLeadership);
		else
		{
			label = LIBRARY->generaltexth->translate("new-horizons.command.value");
			boost::replace_all(label, "%COMMAND%", std::to_string(command->effective()));
		}
		legacyCommandArea->hoverText = efficiency ? legacyCommandArea->text : label;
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
	leadershipGrowthValue->setText("");
	commandArea->text = commandPresentation::commandHelp(*curHero);
	commandArea->hoverText = commandArea->text;
	if(newHorizonsHeroes::usesLeadershipEfficiency(curHero->getCapabilityRules()))
	{
		commandValue->setText(std::to_string(newHorizonsHeroes::leadershipHeroReadout(*curHero).baseLeadership));
		if(const auto * rules = curHero->compiledLeadership();
			rules && curHero->level < static_cast<uint32_t>(std::numeric_limits<int>::max()))
		{
			const int level = static_cast<int>(curHero->level);
			const int growth = rules->rating(level + 1) - rules->rating(level);
			leadershipGrowthValue->setText("+" + std::to_string(growth));
			commandArea->text += "\nNext level grants +" + std::to_string(growth) + " Leadership.";
			commandArea->hoverText = commandArea->text;
		}
		return;
	}
	const auto capacity = curHero->getLeadershipCapacity();
	if(capacity)
		commandValue->setText(std::to_string(capacity->capacity));
	else
	{
		if(curHero && curHero->getHeroClass() && GAME && GAME->interface() && GAME->interface()->cb)
		{
			const auto & worldRules = GAME->interface()->cb->getHeroCapabilityRules();
			if(newHorizonsHeroes::usesRules(worldRules))
			{
				const auto resolved = newHorizonsHeroes::resolveCapabilityRules(worldRules, curHero->getHeroClass()->getId());
				if(newHorizonsHeroes::usesRules(resolved) && resolved.Struct().contains("profile"))
				{
					const int rating = newHorizonsHeroes::capabilityLeadershipRating(resolved, curHero->level);
					const int64_t effective = newHorizonsCommand::effectiveLeadership(*curHero, rating);
					commandValue->setText(std::to_string(effective));
					return;
				}
			}
		}
		const auto value = curHero->getArmyCommand();
		commandValue->setText(value ? std::to_string(value->effective()) : "--");
	}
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
		centerGroup(primSkillValues[i], growthValues[i], heroHeaderRow::primaryCenter(i), 80);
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
		const auto curExp = curHero->exp;
		const auto curLvlExp = LIBRARY->heroh->reqExp(curHero->level);
		const auto nextLvlExp = LIBRARY->heroh->reqExp(curHero->level + 1);
		const auto progress = curExp > curLvlExp ? curExp - curLvlExp : 0;
		const auto span = nextLvlExp > curLvlExp ? nextLvlExp - curLvlExp : 1;
		expValue->setText(std::to_string(progress) + " / " + std::to_string(span));
		xpProgressBar->setProgress(static_cast<double>(progress) / static_cast<double>(span));
		if(expArea)
		{
			expArea->text = "Experience: " + std::to_string(curHero->exp)
				+ "\nCurrent level progress: " + std::to_string(progress) + " / " + std::to_string(span)
				+ "\nNext level requires " + std::to_string(nextLvlExp) + " total experience ("
				+ std::to_string(nextLvlExp > curHero->exp ? nextLvlExp - curHero->exp : 0) + " needed).";
			expArea->hoverText = expArea->text;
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
			spellPointsArea->hoverText = spellPointsArea->text;
		}
	}

	// Row 2: Mana Regen
	if(manaRegenValue)
	{
		const auto regain = curHero->manaRegain();
		manaRegenValue->setText("+" + std::to_string(regain) + " / day");
		if(manaRegenArea)
		{
			manaRegenArea->text = "Mana Regeneration: +" + std::to_string(regain) + " per day.\nPoints of mana naturally recovered at the start of each day.";
			manaRegenArea->hoverText = manaRegenArea->text;
		}
	}

	refreshMovementReadout();

	// Row 3: Vision
	if(visionValue)
	{
		const auto sight = curHero->getSightRadius();
		visionValue->setText(std::to_string(sight));
		if(visionArea)
		{
			visionArea->text = "Vision radius: " + std::to_string(sight) + " tiles.\nScouting distance for clearing fog of war and discovering adventure map objects.";
			visionArea->hoverText = visionArea->text;
		}
	}
}

void CHeroWindow::refreshMovementReadout()
{
	if(movementValue)
	{
		const auto growth = newHorizonsMovement::levelMovementBonus(curHero->getPrimaryGrowthRules(), 2);
		movementGrowthValue->setText(growth > 0 ? "+" + std::to_string(growth) : "");
		const bool embarked = curHero->inBoat();
		if(movementDynamicImage)
		{
			movementDynamicImage->setAnimationPath(AnimationPath::builtin(embarked
				? "NH_perk_navigation" : "NH_hero_movement_44"), 0);
		}
		if(movementDynamicLabel)
		{
			movementDynamicLabel->setText(embarked ? "Sea Movement" : "Movement");
		}
		movementValue->setText(std::to_string(curHero->movementPointsRemaining()) + " / " + std::to_string(curHero->movementPointsLimit()));
		if(movementArea)
		{
			movementArea->text = (embarked ? "Sea Movement points remaining / current limit: " : "Movement points remaining / current limit: ")
				+ std::to_string(curHero->movementPointsRemaining()) + " / " + std::to_string(curHero->movementPointsLimit()) + ".";
			const auto landMovement = newHorizonsMovement::currentDailyMovementBreakdown(curHero, false);
			const auto seaMovement = newHorizonsMovement::currentDailyMovementBreakdown(curHero, true);
			if(landMovement && seaMovement)
			{
				const auto signedValue = [](const std::int64_t v)
				{
					return v > 0 ? "+" + std::to_string(v) : std::to_string(v);
				};
				const auto appendLimitBreakdown = [&signedValue, this](const char * label,
					const newHorizonsMovement::DailyMovementBreakdown & breakdown)
				{
					movementArea->text += "\n" + std::string(label) + " maximum: " + std::to_string(breakdown.limit)
						+ ". Inputs in order (including Logistics and other active bonuses): 200 base; base adjustment " + signedValue(breakdown.baseAdjustment)
						+ "; " + signedValue(breakdown.percentageToBase) + "% to base; flat " + signedValue(breakdown.flat)
						+ " (including " + signedValue(breakdown.levelGrowth) + " from hero levels)"
						+ "; " + signedValue(breakdown.percentageToAll) + "% to all.";
					if(breakdown.lowerBound)
						movementArea->text += " Minimum bound: " + std::to_string(*breakdown.lowerBound) + ".";
					if(breakdown.upperBound)
						movementArea->text += " Maximum bound: " + std::to_string(*breakdown.upperBound) + ".";
				};

				appendLimitBreakdown("Land", *landMovement);
				appendLimitBreakdown("Sea", *seaMovement);
				if(curHero->hasActivePerk("new-horizons:logistics", "new-horizons:logistics.navigation"))
					movementArea->text += "\nSea includes Navigation's +25% in its percent-to-base total.";

				const auto turnInfo = curHero->getTurnInfo(0);
				movementArea->text += "\nSteps: 10 orthogonal / 14 diagonal; final tile cost rounds up after modifiers.";
				movementArea->text += "\nTerrain: x1.40 non-native, x1.80 Desert, x1.00 native. Native means the hero or entire army qualifies; one native stack alone does not suffice.";
				if(turnInfo->hasNewHorizonsPathfinding())
					movementArea->text += " Active Pathfinding halves only the terrain surcharge.";
				if(turnInfo->hasNewHorizonsWayfarer())
					movementArea->text += " Active Wayfarer caps the terrain multiplier at x1.25 after Pathfinding.";
				movementArea->text += "\nRoad: x0.67.";
				if(turnInfo->hasNewHorizonsRoadmaster())
					movementArea->text += " Active Roadmaster further multiplies road cost by x0.75.";
				movementArea->text += "\nSpecial travel: Water Walk/Fly steps use x1.50. Creature Speed is not a Movement modifier.";
			}
			movementArea->hoverText = movementArea->text;
		}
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
