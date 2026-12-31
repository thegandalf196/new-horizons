/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CCreatureWindow.h"
#include "NewHorizonsOrderIndicators.h"
#include "NewHorizonsOrderBadgeHelp.h"
#include "../battle/NewHorizonsOrderPresentation.h"
#include "../GameInstance.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../render/Colors.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"

namespace newHorizonsOrderIndicators
{
namespace
{
using newHorizonsOrderPresentation::text;

bool ordinaryStack(const CStack * stack)
{
	return stack && stack->alive() && !stack->isGhost() && !stack->isTurret()
		&& !stack->hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& stack->unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER;
}

/// Why a stack has no gain from the stance of its army; its price it pays all the same.
std::string stanceNote(const CBattleInfoCallback & battle, BattleSide side, HeroCommand stance, const CStack & stack)
{
	if(stance == HeroCommand::VOLLEY && !stack.isShooter())
		return text("badge.notShooter");
	const auto record = battle.battleGetHeroOrderState(side, stance);
	if(!heroCommands::needsUnmovedStack(stance) || !record || battle.battleOrderBenefitAppliesTo(*record, side, &stack))
		return {};
	// The stance knows the places of the stacks that were there when the round or the stance began.
	const bool arrivedLater = !record->anchorFor(stack.unitId()) && !record->containsHoldBroken(stack.unitId());
	return text(arrivedLater ? "badge.arrived" : "badge.moved");
}
}

std::vector<Indicator> indicators(const CStack * stack)
{
	std::vector<Indicator> result;
	if(!ordinaryStack(stack) || !stack->getBattle())
		return result;
	const auto & battle = *stack->getBattle();
	const auto ownSide = battle.playerToSide(battle.battleGetOwner(stack));

	if(const auto stance = battle.battleGetStance(ownSide); stance != HeroCommand::NONE)
		result.push_back({stance, newHorizonsOrderPresentation::help(stance,
			battle.battleGetCommandValues(ownSide, stance, stack->unitId()), stanceNote(battle, ownSide, stance, *stack))});

	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
		for(const auto & order : battle.battleGetHeroOrderStates(side))
		{
			if(heroCommands::isStance(order.command) || order.primaryTargetUnitId != stack->unitId())
				continue;
			const bool marked = order.command == HeroCommand::FOCUS_FIRE;
			if(marked ? side == ownSide || !order.hasScheduledRecipients(battle.battleGetRound())
				: side != ownSide || !battle.battleOrderBenefitAppliesTo(order, side, stack))
				continue;
			auto note = newHorizonsOrderBadgeHelp::sourceAndExpiry(order, side, battle.battleGetRound()).toString(&GAME->translator());
			if(marked)
				note = text("badge.marked") + "\n" + note;
			result.push_back({order.command, newHorizonsOrderPresentation::help(order.command,
				battle.battleGetCommandValues(side, order.command, stack->unitId()), note,
				newHorizonsOrderPresentation::Duration::NOTED)});
		}
	return result;
}
}

CStackWindow::OrderIndicatorsSection::OrderIndicatorsSection(CStackWindow * owner, int yOffset, const CStack * stack)
	: CWindowSection(owner, {}, yOffset)
{
	OBJECT_CONSTRUCTION;
	// Below the portrait, which is 100px wide. Each kind has a caption and a row of small pictures.
	constexpr int captionHeight = 12;
	constexpr int spacing = 28;
	constexpr int iconSize = 26;
	constexpr int left = 13;
	pos.w = 100;
	pos.h = 0;

	int column = 0;
	std::optional<bool> stanceRow;
	for(const auto & indicator : newHorizonsOrderIndicators::indicators(stack))
	{
		const bool stance = heroCommands::isStance(indicator.command);
		if(stanceRow != stance)
		{
			if(stanceRow)
				pos.h += 3;
			labels.push_back(std::make_shared<CLabel>(55, pos.h, FONT_TINY, ETextAlignment::TOPCENTER, Colors::YELLOW,
				newHorizonsOrderPresentation::text(stance ? "badge.stance" : "badge.order")));
			pos.h += captionHeight + spacing;
			stanceRow = stance;
			column = 0;
		}
		const Point position(left + spacing * column++, pos.h - spacing);
		auto icon = std::make_shared<CAnimImage>(newHorizonsOrderPresentation::icon(indicator.command), 0, 0, position.x, position.y);
		icon->setScale(Point(iconSize, iconSize));
		orderIcons.push_back(std::move(icon));
		clickableAreas.push_back(std::make_shared<LRClickableAreaWText>(Rect(position, Point(iconSize, iconSize)),
			newHorizonsOrderPresentation::name(indicator.command), indicator.description));
	}
}
