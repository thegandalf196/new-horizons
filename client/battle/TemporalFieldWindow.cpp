/*
 * TemporalFieldWindow.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "TemporalFieldWindow.h"
#include "BattleInterface.h"
#include "BattleActionsController.h"
#include "../CPlayerInterface.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/BattleSpellMechanics.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/Problem.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"

#include "../GameEngine.h"
#include "../gui/Shortcut.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/TextControls.h"

TemporalFieldWindow::TemporalFieldWindow(TemporalFieldContext context_)
	: CWindowObject(SHADOW_DISABLED), context(std::move(context_))
{
	constexpr int WINDOW_WIDTH = 450;
	constexpr int WINDOW_HEIGHT = 246;
	pos.w = WINDOW_WIDTH;
	pos.h = WINDOW_HEIGHT;
	center();

	OBJECT_CONSTRUCTION;
	decoration.push_back(std::make_shared<TransparentFilledRectangle>(
		Rect(0, 0, WINDOW_WIDTH, WINDOW_HEIGHT),
		ColorRGBA(24, 29, 35, 255), ColorRGBA(156, 132, 85, 255)));
	decoration.push_back(std::make_shared<CLabel>(WINDOW_WIDTH / 2, 23, FONT_BIG,
		ETextAlignment::CENTER, Colors::YELLOW, "Temporal Field"));
	decoration.push_back(std::make_shared<CLabel>(WINDOW_WIDTH / 2, 47, FONT_SMALL,
		ETextAlignment::CENTER, Colors::WHITE, "Choose how to cast Slow"));

	targetLabel = std::make_shared<CMultiLineLabel>(Rect(18, 62, WINDOW_WIDTH - 36, 50),
		FONT_SMALL, ETextAlignment::TOPLEFT, Colors::WHITE, "");
	costLabel = std::make_shared<CLabel>(18, 119, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::WHITE, "");
	magnitudeLabel = std::make_shared<CLabel>(18, 139, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::WHITE, "Mass magnitude: 60% of ordinary Slow (reduced Initiative)");
	stateLabel = std::make_shared<CLabel>(18, 160, FONT_SMALL, ETextAlignment::TOPLEFT,
		Colors::YELLOW, "");

	ordinaryButton = std::make_shared<CButton>(Point(54, 198), AnimationPath::builtin("settingsWindow/button100"),
		CButton::tooltip("Ordinary Slow", "Continue with Slow's normal target and magnitude."),
		[this] { confirmOrdinary(); });
	ordinaryButton->setTextOverlay("Ordinary", FONT_SMALL, Colors::WHITE);
	ordinaryButton->setHoverable(true);

	massButton = std::make_shared<CButton>(Point(174, 198), AnimationPath::builtin("settingsWindow/button100"),
		CButton::tooltip("Mass Slow", "Affect every eligible enemy stack once this combat at 60% magnitude."),
		[this] { confirmMass(); });
	massButton->setTextOverlay("Mass", FONT_SMALL, Colors::WHITE);
	massButton->setHoverable(true);

	cancelButton = std::make_shared<CButton>(Point(294, 198), AnimationPath::builtin("settingsWindow/button100"),
		CButton::tooltip("Cancel", "Return without spending Mana or the Hero Action."),
		[this] { cancel(); }, EShortcut::GLOBAL_CANCEL);
	cancelButton->setTextOverlay("Cancel", FONT_SMALL, Colors::WHITE);
	cancelButton->setHoverable(true);

	refresh();
}

TemporalFieldValues TemporalFieldWindow::values() const
{
	if(context.evaluate)
		return context.evaluate();
	return context.initial;
}

void TemporalFieldWindow::refresh()
{
	const auto current = values();

	targetLabel->setText(current.eligibleEnemyDescription.empty()
		? "Eligible enemies: none"
		: current.eligibleEnemyDescription);
	costLabel->setText("Mana: Ordinary " + std::to_string(current.ordinaryMana)
		+ "   Mass 3x (" + std::to_string(current.massMana) + ")"
		+ "   Available " + std::to_string(current.availableMana));

	const std::string stateText = current.remaining
		? (current.massAffordable
			? "Temporal Field remaining: 1 cast this combat."
			: "Temporal Field remaining: 1 cast, but Mass Slow is not currently legal.")
		: "Temporal Field is no longer available in this combat. Choose Ordinary or Cancel.";
	stateLabel->setText(statusOverride.empty() ? stateText : statusOverride);

	ordinaryButton->block(false);
	massButton->block(!current.remaining || current.eligibleEnemyCount == 0 || !current.massAffordable);
}

void TemporalFieldWindow::confirmOrdinary()
{
	if(!context.confirmOrdinary || context.confirmOrdinary())
		close();
	else
	{
		statusOverride = "The battle state changed. Choose again or Cancel.";
		refresh();
	}
}

void TemporalFieldWindow::confirmMass()
{
	const auto current = values();
	if(!current.remaining || current.eligibleEnemyCount == 0 || !current.massAffordable)
	{
		statusOverride = "Mass Slow is no longer legal. Choose Ordinary or Cancel.";
		refresh();
		return;
	}

	if(!context.confirmMass || context.confirmMass())
		close();
	else
	{
		statusOverride = "The battle state changed. Choose again or Cancel.";
		refresh();
	}
}

void TemporalFieldWindow::cancel()
{
	if(context.cancel)
		context.cancel();
	close();
}

void TemporalFieldWindow::show(Canvas & to)
{
	refresh();
	CWindowObject::show(to);
}

void TemporalFieldWindow::showAll(Canvas & to)
{
	refresh();
	CWindowObject::showAll(to);
}

auto BattleInterface::makeTemporalFieldEvaluator(BattleID localBattleID, const CSpell * spell)
{
	return [this, localBattleID, spell]() -> TemporalFieldValues
	{
		TemporalFieldValues values;
		if(!curInt || !curInt->cb)
			return values;

		const auto callback = curInt->cb->getBattle(localBattleID);
		const auto * hero = currentHero();
		if(!callback || !callback->getBattle() || !hero || !spell)
			return values;

		values.ordinaryMana = callback->battleGetSpellCost(spell, hero);
		values.massMana = callback->battleGetSpellCost(spell, hero, 3);
		values.availableMana = hero->getManaAvailable();
		const auto side = callback->battleGetMySide();
		values.remaining = side != BattleSide::NONE && !callback->battleWasTemporalFieldUsed(side);

		spells::BattleCast massCast(callback.get(), hero, spells::Mode::HERO, spell);
		massCast.setMassSlow(true);
		auto mechanics = spell->battleMechanics(&massCast);
		spells::Target noTarget;
		noTarget.emplace_back(BattleHex::INVALID);
		if(mechanics)
		{
			spells::detail::ProblemImpl problem;
			values.massAffordable = values.remaining && mechanics->canBeCast(problem);
			const auto affected = mechanics->getAffectedStacks(noTarget);
			values.eligibleEnemyCount = static_cast<int>(affected.size());

			std::string names;
			constexpr size_t maxPreviewNames = 3;
			for(size_t index = 0; index < affected.size() && index < maxPreviewNames; ++index)
			{
				if(!names.empty())
					names += ", ";
				names += affected[index]->unitType()->getNamePluralTranslated();
			}
			if(affected.size() > maxPreviewNames)
				names += ", ...";
			values.eligibleEnemyDescription = "Eligible enemies (" + std::to_string(values.eligibleEnemyCount) + "): " + names;
		}
		return values;
	};
}

auto BattleInterface::makeTemporalFieldConfirmation(const BattleAction & pending, BattleID localBattleID,
	const CSpell * spell)
{
	return [this, pending, localBattleID, spell]() -> bool
	{
		if(!curInt || !curInt->cb)
			return false;
		const auto callback = curInt->cb->getBattle(localBattleID);
		const auto * hero = currentHero();
		if(!callback || !callback->getBattle() || !hero || !spell
			|| !hero->hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.temporalField"))
			return false;
		if(newHorizonsMagic::hasDistinctMassSlow(callback->getBattle()->getMagicRules()))
			return false;

		const auto side = callback->battleGetMySide();
		if(side == BattleSide::NONE || callback->battleWasTemporalFieldUsed(side))
			return false;

		spells::BattleCast massCast(callback.get(), hero, spells::Mode::HERO, spell);
		massCast.setMassSlow(true);
		auto mechanics = spell->battleMechanics(&massCast);
		if(!mechanics)
			return false;
		spells::detail::ProblemImpl problem;
		if(!mechanics->canBeCast(problem))
			return false;
		spells::Target noTarget;
		noTarget.emplace_back(BattleHex::INVALID);
		if(mechanics->getAffectedStacks(noTarget).empty())
			return false;

		BattleAction action = pending;
		action.target.clear();
		action.aimToHex(BattleHex::INVALID);
		action.spellMassSlow = true;
		curInt->cb->battleMakeSpellAction(localBattleID, action);
		if(actionsController)
			actionsController->endCastingSpell();
		return true;
	};
}

void BattleInterface::installTemporalFieldUI()
{
	if(!actionsController)
		return;

	actionsController->setTemporalFieldFactory(
		[this](const BattleAction & pending)
			-> std::optional<TemporalFieldContext>
		{
			if(!curInt || !curInt->cb || pending.spell != SpellID(SpellID::SLOW))
				return std::nullopt;

			const BattleID localBattleID = getBattleID();
			const auto callback = curInt->cb->getBattle(localBattleID);
			const auto * hero = currentHero();
			const auto * spell = pending.spell.toSpell();
			if(!callback || !callback->getBattle() || !hero || !spell
				|| !hero->hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.temporalField"))
				return std::nullopt;
			if(newHorizonsMagic::hasDistinctMassSlow(callback->getBattle()->getMagicRules()))
				return std::nullopt;

			const auto casterSide = callback->battleGetMySide();
			if(casterSide == BattleSide::NONE)
				return std::nullopt;

			auto evaluate = makeTemporalFieldEvaluator(localBattleID, spell);

			TemporalFieldContext context;
			context.anchor = ENGINE->getCursorPosition();
			context.initial = evaluate();
			context.evaluate = evaluate;
			context.confirmOrdinary = [this]
			{
				return actionsController && actionsController->continueOrdinarySpellcast();
			};
			context.confirmMass = makeTemporalFieldConfirmation(pending, localBattleID, spell);
			context.cancel = [this]
			{
				if(actionsController)
					actionsController->endCastingSpell();
			};
			return context;
		});
}
