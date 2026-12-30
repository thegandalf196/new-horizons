/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleHeroActionWindow.h"
#include "BattleActionsController.h"
#include "BattleInterface.h"
#include "NewHorizonsOrderPresentation.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../widgets/Buttons.h"
#include "../widgets/TextControls.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/texts/MetaString.h"

using namespace newHorizonsOrderPresentation;

namespace
{
/// Why the hero can choose nothing at the moment, whatever it has left to pay with.
std::string unavailableReason(BattleInterface & owner)
{
	const auto callback = owner.getBattle();
	if(!callback->battleUsesHeroCommands())
		return text("reason.notEnabled");
	if(!owner.currentHero())
		return text("reason.noHero");
	if(owner.curInt->isAutoFightOn)
		return text("reason.autofight");
	if(owner.isInTacticsMode())
		return text("reason.tactics");
	if(owner.actionsController->heroSpellcastingModeActive())
		return text("reason.targeting");
	if(!owner.makingTurn())
		return text("reason.notYourTurn");
	return {};
}

std::string filled(const std::string & name, const std::vector<std::string> & values)
{
	auto result = MetaString::createFromTextID("new-horizons.combat.orders." + name);
	for(const auto & value : values)
		result.replaceRawString(value);
	return result.toString(&GAME->translator());
}

/// Labels redraw the window whenever their text is set, and the window refreshes while it is drawn.
void setText(CLabel & label, const std::string & value)
{
	if(label.getText() != value)
		label.setText(value);
}

/// The box of the window: the last line tells of the Order that the hero has given this round.
std::string orderOfThisRound(const CPlayerBattleCallback & callback, BattleSide side)
{
	for(const auto & order : callback.battleGetHeroOrderStates(side))
	{
		if(heroCommands::isStance(order.command) || order.issuedRound != callback.battleGetRound())
			continue;
		const auto * target = callback.battleGetUnitByID(order.primaryTargetUnitId);
		if(target && target->unitType())
			return filled("given", {name(order.command), target->unitType()->getNamePluralTranslated()});
	}
	return text("cost");
}

/// Second Wind needs such a stack, so none is the usual reason why it is closed early in a round.
bool hasStackThatActed(const CBattleInfoEssentials & callback, BattleSide side)
{
	return !callback.battleGetUnitsIf([side](const battle::Unit * unit)
	{
		return unit->unitSide() == side && unit->alive() && unit->moved();
	}).empty();
}
}

void BattleHeroActionWindow::refreshTile(Tile & tile, BattleInterface & owner, const std::string & commonReason)
{
	const auto callback = owner.getBattle();
	const auto side = callback->battleGetMySide();
	const bool stance = heroCommands::isStance(tile.command);
	const bool stanceInForce = stance && callback->battleGetStance(side) == tile.command;
	const auto given = stance ? std::nullopt : callback->battleGetHeroOrderState(side, tile.command);
	const bool active = stanceInForce || (given && given->issuedRound == callback->battleGetRound());

	// The free Order of a champion class pays for an Order, never for a stance.
	auto reason = stanceInForce ? text("reason.inForce") : commonReason;
	if(reason.empty() && !callback->battleGetOrderActionAllowance(side, tile.command))
		reason = text("reason.spent");
	if(reason.empty() && stance && !callback->battleCanUseHeroCommand(side, tile.command))
		reason = text("reason.unavailable");
	if(reason.empty() && !stance && !callback->battleCanBeginHeroCommand(side, tile.command))
		reason = text(tile.command == HeroCommand::SECOND_WIND && !hasStackThatActed(*callback, side)
			? "reason.noneActed" : "reason.noTarget");
	const bool available = reason.empty();

	const auto values = callback->battleGetCommandValues(side, tile.command);
	setText(*tile.effect, values ? newHorizonsOrderPresentation::tile(tile.command, *values) : std::string{});
	tile.button->setHelp(CButton::tooltip(newHorizonsOrderPresentation::hover(tile.command, values),
		newHorizonsOrderPresentation::help(tile.command, values, available ? "" : stanceInForce ? reason : filled("notNow", {reason}))));

	// The stance in force stays bright even after the Hero Action is spent; a click on it does nothing.
	tile.button->block(!available && !stanceInForce);
	tile.button->setSoundDisabled(stanceInForce);
	tile.button->addUsedEvents(SHOW_POPUP);
	const auto next = active ? BattleOrderPanel::State::ACTIVE
		: available ? BattleOrderPanel::State::READY : BattleOrderPanel::State::UNAVAILABLE;
	if(tile.panel->getState() == next)
		return;
	// What is in force keeps its bright picture, also while the button is blocked.
	if(active)
		tile.button->setImageOrder(3, 1, 3, 3);
	else
		tile.button->setImageOrder(0, 1, 2, 3);
	tile.panel->setState(next);
}

void BattleHeroActionWindow::refresh()
{
	const auto owner = currentBattle();
	if(!owner)
	{
		for(auto & tile : tiles)
		{
			tile.button->block(true);
			tile.panel->setState(BattleOrderPanel::State::UNAVAILABLE);
		}
		setText(*state, text("reason.closed"));
		return;
	}
	const auto callback = owner->getBattle();
	const auto side = callback->battleGetMySide();
	const auto stance = callback->battleGetStance(side);
	const auto reason = unavailableReason(*owner);
	const bool heroActionSpent = callback->battleHeroActionAllowanceCounts(side).heroActions == 0;
	const auto paying = callback->battleGetOrderActionAllowance(side);
	const bool freeOrder = paying && paying->source == HeroActionAllowanceState::GrantSource::CHAMPION_CLASS;
	for(auto & tile : tiles)
		refreshTile(tile, *owner, reason);

	const auto values = callback->battleGetCommandValues(side, stance);
	setText(*inForce, values ? newHorizonsOrderPresentation::inForce(stance, *values) : std::string{});
	setText(*cost, orderOfThisRound(*callback, side));
	setText(*state, filled("state", {stance == HeroCommand::NONE ? text("state.none") : name(stance),
		heroActionSpent && !freeOrder ? text("reason.spent") : !reason.empty() ? reason
			: heroActionSpent ? text("state.freeOrder") : freeOrder ? text("state.availableAndFree") : text("state.available")}));
}
