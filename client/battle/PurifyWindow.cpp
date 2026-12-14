/*
 * PurifyWindow.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "PurifyWindow.h"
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
#include "ConsecratedArmsPrayerFlow.h"
#include "../gui/WindowHandler.h"
#include "../../lib/spells/NewHorizonsPurify.h"

#include "../GameEngine.h"
#include "../gui/Shortcut.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/ObjectLists.h"
#include "../widgets/TextControls.h"
#include "../render/Colors.h"
#include "render/Canvas.h"
#include "render/CanvasImage.h"
#include "render/IImage.h"
#include "render/IRenderHandler.h"

#include <algorithm>
#include <optional>
#include <ranges>

namespace
{
constexpr int ROW_HEIGHT = 36;
constexpr size_t VISIBLE_ROWS = 8;

struct PurifyOption
{
	int32_t unitId = -1;
	std::string stackName;
	SpellID spell;
	std::string spellName;
	int maximumSpellEffectChoices = 1;
	bool automaticPhysicalEffect = false;
	std::string automaticDescription;
};

size_t selectedCountFor(const PurifyEffectSelection & selected, int32_t unitId)
{
	return static_cast<size_t>(std::ranges::count_if(selected, [unitId](const auto & choice)
	{
		return choice.first == unitId;
	}));
}
}

struct PurifyWindow::SelectionModel
{
	std::vector<PurifyOption> options;
	PurifyEffectSelection selected;
};

namespace
{
class PurifyEffectRow final : public CIntObject
{
	std::weak_ptr<PurifyWindow::SelectionModel> selection;
	PurifyOption option;
	std::function<void()> changed;
	std::shared_ptr<CLabel> stackLabel;
	std::shared_ptr<CLabel> spellLabel;
	std::shared_ptr<CButton> chooseButton;

	bool isSelected(const PurifyWindow::SelectionModel & model) const
	{
		return !option.automaticPhysicalEffect
			&& std::ranges::find(model.selected, std::pair{option.unitId, option.spell}) != model.selected.end();
	}

	void toggle()
	{
		if(option.automaticPhysicalEffect)
			return;
		auto model = selection.lock();
		if(!model)
			return;

		const auto choice = std::pair{option.unitId, option.spell};
		const auto found = std::ranges::find(model->selected, choice);
		if(found != model->selected.end())
			model->selected.erase(found);
		else if(selectedCountFor(model->selected, option.unitId) < static_cast<size_t>(option.maximumSpellEffectChoices))
			model->selected.push_back(choice);

		if(changed)
			changed();
	}

public:
	PurifyEffectRow(std::weak_ptr<PurifyWindow::SelectionModel> selection_, PurifyOption option_, std::function<void()> changed_)
		: selection(std::move(selection_)), option(std::move(option_)), changed(std::move(changed_))
	{
		pos.w = 560;
		pos.h = ROW_HEIGHT;
		OBJECT_CONSTRUCTION;
		stackLabel = std::make_shared<CLabel>(4, 1, FONT_TINY, ETextAlignment::TOPLEFT, Colors::YELLOW, "");
		spellLabel = std::make_shared<CLabel>(4, 17, FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE, option.spellName);
		stackLabel->setMaxWidth(452);
		spellLabel->setMaxWidth(452);
		chooseButton = std::make_shared<CButton>(Point(466, 1), AnimationPath::builtin("settingsWindow/button80"),
			CButton::tooltip("Select effect group"), [this] { toggle(); });
		chooseButton->setHoverable(true);
		refresh();
	}

	void refresh()
	{
		auto model = selection.lock();
		const bool selected = model && isSelected(*model);
		const auto selectedForStack = model ? selectedCountFor(model->selected, option.unitId) : 0;
		const bool atLimit = selectedForStack >= static_cast<size_t>(option.maximumSpellEffectChoices);
		stackLabel->setText(option.stackName + (option.automaticPhysicalEffect ? "" : "  "
			+ std::to_string(selectedForStack) + "/" + std::to_string(option.maximumSpellEffectChoices)));
		chooseButton->setTextOverlay(option.automaticPhysicalEffect ? "Auto" : (selected ? "Chosen" : "Choose"),
			FONT_TINY, selected ? Colors::YELLOW : Colors::WHITE);
		chooseButton->setBorderColor(selected ? std::optional<ColorRGBA>(Colors::YELLOW) : std::nullopt);
		chooseButton->block(option.automaticPhysicalEffect || !model || (!selected && atLimit));
		const bool physicalPoisonChoice = option.spell == SpellID::NONE && !option.automaticPhysicalEffect;
		chooseButton->setHelp(CButton::tooltip(option.automaticPhysicalEffect ? "Automatic Purify effect"
			: (physicalPoisonChoice ? "Select physical Poison"
				: (selected ? "Remove this effect group" : "Select this effect group")),
			option.automaticPhysicalEffect ? option.automaticDescription
				: (physicalPoisonChoice ? "Remove this stack's stored physical Poison as one per-stack choice."
					: (selected ? "Remove this source-spell group from the Purify selection."
						: (atLimit ? "This stack has reached its per-stack Purify limit."
							: "Choose this temporary negative spell effect group for this stack.")))));
	}
};
}

std::optional<PurifyEffectSelection> validatedPurifyChoices(
	const std::vector<newHorizonsPurify::EligibleStack> & currentEligible, const PurifyEffectSelection & choices)
{
	PurifyEffectSelection accepted;
	accepted.reserve(choices.size());
	for(size_t index = 0; index < choices.size(); ++index)
	{
		const auto & choice = choices[index];
		if(std::ranges::find(accepted, choice) != accepted.end())
			return std::nullopt;

		const auto stack = std::ranges::find_if(currentEligible, [&choice](const auto & eligible)
		{
			return eligible.unitId == choice.first;
		});
		if(stack == currentEligible.end())
			return std::nullopt;
		if(choice.second == newHorizonsPurify::physicalPoisonChoiceID())
		{
			if(!stack->physicalPoison || stack->physicalPoisonAutomaticallyCleared)
				return std::nullopt;
		}
		else if(std::ranges::find(stack->spellEffectGroups, choice.second) == stack->spellEffectGroups.end())
			return std::nullopt;

		const auto countForStack = std::ranges::count_if(choices, [&choice](const auto & selected)
		{
			return selected.first == choice.first;
		});
		if(countForStack > stack->maximumSpellEffectChoices)
			return std::nullopt;
		accepted.push_back(choice);
	}
	return accepted;
}

PurifyWindow::PurifyWindow(PurifyContext context_)
	: CWindowObject(BORDERED), context(std::move(context_)), selection(std::make_shared<SelectionModel>())
{
	constexpr int WINDOW_WIDTH = 640;
	constexpr int WINDOW_HEIGHT = 500;
	pos.w = WINDOW_WIDTH;
	pos.h = WINDOW_HEIGHT;
	center();
	for(const auto & stack : context.stacks)
	{
		for(const auto & [spell, spellName] : stack.eligibleEffects)
			selection->options.push_back({stack.unitId, stack.stackName, spell, spellName, stack.maximumSpellEffectChoices, false, {}});
		if(stack.physicalPoisonAutomaticallyCleared)
			selection->options.push_back({stack.unitId, stack.stackName, SpellID::NONE,
				"Physical Poison (Purifier removes this extra effect)", stack.maximumSpellEffectChoices, true,
				"Purifier removes this physical Poison without using a selection slot."});
		if(stack.graveDustAutomaticallyCleared)
			selection->options.push_back({stack.unitId, stack.stackName, SpellID::NONE,
				"Grave Dust (Purifier removes this extra effect)", stack.maximumSpellEffectChoices, true,
				"Purifier removes Grave Dust without using a selection slot."});
		if(stack.stunAutomaticallyCleared)
			selection->options.push_back({stack.unitId, stack.stackName, SpellID::NONE,
				"Stun (Purifier removes this extra effect)", stack.maximumSpellEffectChoices, true,
				"Purifier removes Stun without using a selection slot."});
		if(stack.crippleAutomaticallyCleared)
			selection->options.push_back({stack.unitId, stack.stackName, SpellID::NONE,
				"Cripple (Purifier removes this extra effect)", stack.maximumSpellEffectChoices, true,
				"Purifier removes Cripple without using a selection slot."});
	}

	OBJECT_CONSTRUCTION;
	auto leather = ENGINE->renderHandler().createImage(Point(WINDOW_WIDTH, WINDOW_HEIGHT), CanvasScalingPolicy::AUTO);
	auto canvas = leather->getCanvas();
	canvas.fillTexture(ENGINE->renderHandler().loadImage(ImageLocator(ImagePath::builtin("DiBoxBck"), EImageBlitMode::OPAQUE)));
	background = std::make_shared<CPicture>(std::static_pointer_cast<IImage>(leather), Point(0, 0));

	decoration.push_back(std::make_shared<CLabel>(WINDOW_WIDTH / 2, 19, FONT_MEDIUM,
		ETextAlignment::CENTER, Colors::YELLOW, "Purify"));
	decoration.push_back(std::make_shared<CLabel>(WINDOW_WIDTH / 2, 41, FONT_TINY,
		ETextAlignment::CENTER, Colors::WHITE, "Choose negative magical or bodily effects within two hexes"));
	decoration.push_back(std::make_shared<CLabel>(WINDOW_WIDTH / 2, 60, FONT_TINY,
		ETextAlignment::CENTER, Colors::WHITE,
		"Center: row " + std::to_string(context.center.getY() + 1) + ", column " + std::to_string(context.center.getX() + 1)));
	decoration.push_back(std::make_shared<TransparentFilledRectangle>(Rect(13, 81, 614, 307),
		ColorRGBA(26, 23, 18, 155), ColorRGBA(119, 93, 56, 255)));

	const std::weak_ptr<SelectionModel> weakSelection = selection;
	options = std::make_shared<CListBox>([weakSelection, this](size_t index) -> std::shared_ptr<CIntObject>
	{
		auto model = weakSelection.lock();
		if(!model || index >= model->options.size())
			return std::make_shared<CIntObject>();
		return std::make_shared<PurifyEffectRow>(weakSelection, model->options[index], [this] { refresh(); });
	}, Point(22, 91), Point(0, ROW_HEIGHT), VISIBLE_ROWS, selection->options.size(), 0,
		selection->options.size() > VISIBLE_ROWS ? 1 : 0, Rect(584, 0, 288, 288));

	stateLabel = std::make_shared<CMultiLineLabel>(Rect(18, 393, WINDOW_WIDTH - 36, 37),
		FONT_TINY, ETextAlignment::TOPLEFT, Colors::WHITE, "");
	confirmButton = std::make_shared<CButton>(Point(436, 445), AnimationPath::builtin("settingsWindow/button80"),
		CButton::tooltip("Confirm Purify", "Submit the selected stack and effect choices through the normal authoritative hero-spell request."),
		[this] { confirm(); });
	confirmButton->setTextOverlay("Confirm", FONT_SMALL, Colors::WHITE);
	confirmButton->setHoverable(true);
	cancelButton = std::make_shared<CButton>(Point(536, 445), AnimationPath::builtin("settingsWindow/button80"),
		CButton::tooltip("Cancel", "Return to battle without spending Mana or the Hero Action."),
		[this] { cancel(); }, EShortcut::GLOBAL_CANCEL);
	cancelButton->setTextOverlay("Cancel", FONT_SMALL, Colors::WHITE);
	cancelButton->setHoverable(true);
	refresh();
}

void PurifyWindow::refresh()
{
	if(options)
		for(const auto & item : options->getItems())
			if(auto row = std::dynamic_pointer_cast<PurifyEffectRow>(item))
				row->refresh();

	const size_t selectedStacks = std::ranges::count_if(context.stacks, [this](const PurifyStackChoices & stack)
	{
		return selectedCountFor(selection->selected, stack.unitId) > 0;
	});
	std::string state = "Selected " + std::to_string(selection->selected.size()) + " effect(s) across "
		+ std::to_string(selectedStacks) + " stack(s). Maximum "
		+ std::to_string(context.maximumSpellEffectChoices) + " per stack.";
	if(context.purifierWillClearPhysicalPoison)
		state += "\nPurifier also removes physical Poison from each affected stack.";
	if(context.purifierWillClearGraveDust)
		state += "\nPurifier also removes Grave Dust from each affected stack.";
	if(context.purifierWillClearStun)
		state += "\nPurifier also removes Stun from each affected stack.";
	if(context.purifierWillClearCripple)
		state += "\nPurifier also removes Cripple from each affected stack.";
	if(selection->options.empty())
		state = "No eligible temporary spell effects are in this area. Confirm is unavailable.";
	if(stateLabel && stateLabel->getText() != state)
		stateLabel->setText(state);

	const bool hasSelectableGroups = !selection->selected.empty();
	confirmButton->block(!context.confirm || (!hasSelectableGroups && !context.purifierWillClearPhysicalPoison && !context.purifierWillClearGraveDust
		&& !context.purifierWillClearStun && !context.purifierWillClearCripple));
}

void PurifyWindow::confirm()
{
	if(!context.confirm || (selection->selected.empty() && !context.purifierWillClearPhysicalPoison && !context.purifierWillClearGraveDust
		&& !context.purifierWillClearStun && !context.purifierWillClearCripple))
	{
		refresh();
		return;
	}
	if(context.confirm(selection->selected))
		close();
	else
	{
		stateLabel->setText("The battle changed. Review the current choices or Cancel.");
		confirmButton->block(true);
	}
}

void PurifyWindow::cancel()
{
	if(context.cancel)
		context.cancel();
	close();
}

namespace
{
void appendPurifyPickerStacks(PurifyContext & context, const std::vector<newHorizonsPurify::EligibleStack> & eligibleStacks,
	const std::shared_ptr<CPlayerBattleCallback> & callback, BattleSide casterSide)
{
	context.stacks.reserve(eligibleStacks.size());
	for(const auto & eligible : eligibleStacks)
	{
		const auto * unit = callback->battleGetUnitByID(static_cast<uint32_t>(eligible.unitId));
		if(!unit || !unit->alive() || unit->unitSide() != casterSide || !unit->unitType())
			continue;

		PurifyStackChoices display;
		display.unitId = eligible.unitId;
		display.stackName = std::to_string(unit->getCount()) + " "
			+ (unit->getCount() == 1 ? unit->unitType()->getNameSingularTranslated()
				: unit->unitType()->getNamePluralTranslated());
		display.maximumSpellEffectChoices = eligible.maximumSpellEffectChoices;
		display.physicalPoisonAutomaticallyCleared = eligible.physicalPoisonAutomaticallyCleared;
		display.graveDustAutomaticallyCleared = eligible.graveDustAutomaticallyCleared;
		display.stunAutomaticallyCleared = eligible.stunAutomaticallyCleared;
		display.crippleAutomaticallyCleared = eligible.crippleAutomaticallyCleared;
		if(eligible.physicalPoison && !eligible.physicalPoisonAutomaticallyCleared)
			display.eligibleEffects.emplace_back(newHorizonsPurify::physicalPoisonChoiceID(), "Physical Poison");
		for(const auto sourceSpell : eligible.spellEffectGroups)
		{
			const auto * source = sourceSpell.toSpell();
			if(source)
				display.eligibleEffects.emplace_back(sourceSpell, source->getNameTranslated());
		}
		context.purifierWillClearPhysicalPoison |= display.physicalPoisonAutomaticallyCleared;
		context.purifierWillClearGraveDust |= display.graveDustAutomaticallyCleared;
		context.purifierWillClearStun |= display.stunAutomaticallyCleared;
		context.purifierWillClearCripple |= display.crippleAutomaticallyCleared;
		context.stacks.push_back(std::move(display));
	}
}
}

auto BattleInterface::makePurifyConfirmation(const BattleAction & pending, BattleID localBattleID,
	const BattleHex & center, ObjectInstanceID heroID, uint64_t session)
{
	return [this, pending, localBattleID, center, heroID, session](const PurifyEffectSelection & choices)
		-> bool
	{
		if(!actionsController || actionsController->getCastingSession() != session
			|| !actionsController->heroSpellcastingModeActive() || !makingTurn() || !curInt || !curInt->cb)
			return false;

		const auto callback = curInt->cb->getBattle(localBattleID);
		const auto * hero = currentHero();
		const auto * spell = pending.spell.toSpell();
		if(!callback || !callback->getBattle() || !hero || hero->id != heroID || !spell
			|| !newHorizonsPurify::enabled(callback->getBattle()->getMagicRules(), pending.spell))
			return false;

		const bool purifierPerk = newHorizonsPurify::hasPurifierPerk(hero);
		const int32_t spellPower = hero->getEffectPower(spell);
		const BattleSide casterSide = callback->battleGetMySide();
		if(pending.side != casterSide)
			return false;
		const auto currentEligible = newHorizonsPurify::eligibleStacks(
			*callback, casterSide, center, spellPower, purifierPerk);

		auto accepted = validatedPurifyChoices(currentEligible, choices);
		if(!accepted)
			return false;

		const bool clearsAutomaticPhysicalEffect = std::ranges::any_of(currentEligible, [](const auto & eligible)
		{
			return eligible.physicalPoisonAutomaticallyCleared || eligible.graveDustAutomaticallyCleared
				|| eligible.stunAutomaticallyCleared || eligible.crippleAutomaticallyCleared;
		});
		if(accepted->empty() && !clearsAutomaticPhysicalEffect)
			return false;

		spells::BattleCast preview(callback.get(), hero, spells::Mode::HERO, spell);
		auto mechanics = spell->battleMechanics(&preview);
		spells::detail::ProblemImpl problem;
		battle::Target targetCheck;
		targetCheck.emplace_back(center);
		if(!mechanics || !mechanics->canBeCast(problem) || !mechanics->canBeCastAt(targetCheck, problem))
			return false;

		BattleAction action = pending;
		action.target.clear();
		action.aimToHex(center);
		action.spellPurifyChoices = std::move(*accepted);
		consecratedArmsPrayerUI::submitHeroSpell(CPlayerInterface::battleInt, action,
			[this, localBattleID](const BattleAction & action)
			{
				if(curInt && curInt->cb)
					curInt->cb->battleMakeSpellAction(localBattleID, action);
			});
		actionsController->endCastingSpell();
		return true;
	};
}

void BattleInterface::installPurifyUI()
{
	if(!actionsController)
		return;

	actionsController->setPurifyPicker([this](const BattleAction & pending, const BattleHex & center)
	{
		const BattleID localBattleID = getBattleID();
		const auto callback = curInt && curInt->cb ? curInt->cb->getBattle(localBattleID) : nullptr;
		const auto * hero = currentHero();
		const auto * spell = pending.spell.toSpell();
		if(!callback || !callback->getBattle() || !hero || !spell || !center.isValid()
			|| pending.side != callback->battleGetMySide()
			|| !newHorizonsPurify::enabled(callback->getBattle()->getMagicRules(), pending.spell))
		{
			if(actionsController)
				actionsController->endCastingSpell();
			if(curInt)
				curInt->showInfoDialog("Purify is no longer available in this battle.");
			return true;
		}

		const bool purifierPerk = newHorizonsPurify::hasPurifierPerk(hero);
		const int32_t spellPower = hero->getEffectPower(spell);
		const int32_t maximumChoices = newHorizonsPurify::maximumSpellEffectChoices(
			callback->getBattle()->getMagicRules(), hero, spellPower);
		const BattleSide casterSide = callback->battleGetMySide();
		const auto eligibleStacks = newHorizonsPurify::eligibleStacks(
			*callback, casterSide, center, spellPower, purifierPerk);

		PurifyContext context;
		context.center = center;
		context.maximumSpellEffectChoices = maximumChoices;
		appendPurifyPickerStacks(context, eligibleStacks, callback, casterSide);

		const bool hasSelectableEffects = std::ranges::any_of(context.stacks, [](const PurifyStackChoices & stack)
		{
			return !stack.eligibleEffects.empty();
		});
		if(!hasSelectableEffects && !context.purifierWillClearPhysicalPoison && !context.purifierWillClearGraveDust
			&& !context.purifierWillClearStun && !context.purifierWillClearCripple)
		{
			if(actionsController)
				actionsController->endCastingSpell();
			curInt->showInfoDialog("No eligible negative magical or bodily effects are within two hexes.");
			return true;
		}

		const auto heroID = hero->id;
		const auto session = actionsController->getCastingSession();
		context.confirm = makePurifyConfirmation(pending, localBattleID, center, heroID, session);
		context.cancel = [this]
		{
			if(actionsController)
				actionsController->endCastingSpell();
		};

		ENGINE->windows().createAndPushWindow<PurifyWindow>(std::move(context));
		return true;
	});
}
