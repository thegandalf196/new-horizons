/*
 * BattleOrderPresentation.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "BattleInterface.h"
#include "BattleAnimationClasses.h"
#include "BattleEffectsController.h"
#include "BattleHero.h"
#include "BattleStacksController.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsHeroLuck.h"
#include "../../lib/battle/NewHorizonsFrozen.h"

namespace
{
struct OrderEffect
{
	HeroCommand command;
	const char * animation;
	const char * mirroredAnimation; // For the right-hand army, when the picture faces the enemy.
	const char * sound;
	float transparency;
};

// Each Order has its own animation and sound, shared with no spell and no other Order.
// CI/check_order_effects.py reads these rows. Protect and Flank are retired: current rules
// never issue them, and they keep the spell resources they always had.
constexpr std::array orderEffects = {
	OrderEffect{HeroCommand::CHARGE, "NH_order_charge", "NH_order_charge_mirrored", "nh_order_charge.wav", 1.f},
	OrderEffect{HeroCommand::HOLD_THE_LINE, "NH_order_holdTheLine", nullptr, "nh_order_holdTheLine.wav", 1.f},
	OrderEffect{HeroCommand::RIPOSTE, "NH_order_riposte", nullptr, "nh_order_riposte.wav", 1.f},
	OrderEffect{HeroCommand::BRACE, "NH_order_brace", nullptr, "nh_order_brace.wav", 1.f},
	OrderEffect{HeroCommand::FOCUS_FIRE, "NH_order_focusFire", nullptr, "nh_order_focusFire.wav", 1.f},
	OrderEffect{HeroCommand::FEINT, "NH_order_feint", "NH_order_feint_mirrored", "nh_order_feint.wav", 1.f},
	OrderEffect{HeroCommand::VANGUARD, "NH_order_vanguard", nullptr, "nh_order_vanguard.wav", 1.f},
	OrderEffect{HeroCommand::SECOND_WIND, "NH_order_secondWind", nullptr, "nh_order_secondWind.wav", 1.f},
	OrderEffect{HeroCommand::PROTECT, "C01SPA0", nullptr, "AIRSHELD", 1.f},
	OrderEffect{HeroCommand::FLANK, "C07SPA1", nullptr, "DISRUPTR", 0.5f},
};

// Own the existing nonmagical raise-arm gesture through the ordinary battle
// barrier, including Orders with no visible troop recipients.
class HeroOrderGestureAnimation final : public BattleAnimation
{
	std::shared_ptr<BattleHero> hero;
	bool finished = false;
	std::function<void()> onFinished;

	bool init() override
	{
		hero->setPhase(EHeroAnimType::VICTORY);
		hero->play();
		hero->onPhaseFinished([this]() { finished = true; });
		return true;
	}

public:
	HeroOrderGestureAnimation(BattleInterface & owner, std::shared_ptr<BattleHero> hero,
		std::function<void()> onFinished)
		: BattleAnimation(owner), hero(std::move(hero)), onFinished(std::move(onFinished))
	{
	}

	~HeroOrderGestureAnimation() override
	{
		hero->onPhaseFinished({});
	}

	void tick(uint32_t) override
	{
		if(finished)
		{
			// Resetting the owner's unique_ptr destroys this animation. Keep the
			// callable alive independently until its invocation has returned.
			const auto complete = onFinished;
			complete();
		}
	}
};
}

void BattleInterface::presentAcceptedHeroOrder(const BattleAction & action)
{
	// Consume before playback: both-side/hotseat callbacks and duplicate
	// EndAction delivery must not replay the same presentation.
	const auto pending = std::move(pendingHeroOrderPresentation);
	if(!pending || action.actionType != EActionType::HERO_COMMAND
		|| pending->side != action.side || pending->command != action.command
		|| pendingHeroOrderRound != getBattle()->battleGetRound()
		|| !getBattle()->getBattle()->getHeroCommandUsed(action.side)
		|| (getBattle()->getBattle()->getActiveOrder(action.side) != action.command
			&& !getBattle()->battleGetHeroOrderState(action.side, action.command)))
		return;

	// Observe only the public ledger transition. Requalifying the grant with
	// a player-scoped callback could hide an enemy hero's accepted entitlement.
	if(!pendingHeroOrderGrantIds.empty())
	{
		const auto & ledger = getBattle()->getBattle()->getHeroActionAllowances(action.side);
		const auto wasConsumed = [&ledger](uint32_t id)
		{
			return std::ranges::none_of(ledger.grants, [id](const auto & grant) { return grant.id == id; });
		};
		if(std::ranges::none_of(pendingHeroOrderGrantIds, wasConsumed))
			return;
	}

	const auto state = getBattle()->battleGetHeroOrderState(action.side, action.command);
	if(heroCommands::isCanonicalRules(getBattle()->getBattle()->getHeroCommandRules())
		&& (!state || state->command != action.command || state->issuedRound != pendingHeroOrderRound))
		return;

	// The pending action was consumed above, so repeated EndAction cannot
	// replay Lucky Day. Heroic Spirit now contributes captured efficiency, not a proc.
	if(state)
		presentHeroPositiveProcs(action.side,
			state->heroLuck && state->heroLuck->has(newHorizonsHeroLuck::Proc::LuckyDay), false, false,
			false,
			false, static_cast<int>(action.command),
			state->heroLuck ? &*state->heroLuck : nullptr,
			nullptr, 0);

	const auto effect = std::ranges::find(orderEffects, action.command, &OrderEffect::command);
	if(effect == orderEffects.end())
		return;
	const bool mirrored = action.side == BattleSide::DEFENDER && effect->mirroredAnimation;
	const char * animation = mirrored ? effect->mirroredAnimation : effect->animation;

	BattleHexArray targets;
	const auto addTarget = [this, &targets](uint32_t unitId)
	{
		const auto * unit = getBattle()->battleGetUnitByID(unitId);
		if(unit && unit->alive() && !unit->isGhost() && unit->getPosition().isValid())
			targets.insert(unit->getPosition());
	};
	if(action.command == HeroCommand::VANGUARD && state && state->revision)
	{
		for(const auto * unit : getBattle()->battleAliveUnits())
			if(state->revision->contains(unit->unitId()))
				addTarget(unit->unitId());
	}
	else if(action.command == HeroCommand::FEINT)
	{
		for(const auto * stack : getBattle()->battleGetAllStacks(true))
			if(stack && stack->alive() && !stack->isGhost()
				&& getBattle()->battleGetOwner(stack) == getBattle()->sideToPlayer(action.side)
				&& !stack->isTurret() && !stack->hasBonusOfType(BonusType::SIEGE_WEAPON)
				&& stack->unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER
				&& !stack->isFrozen() && !newHorizonsFrozen::isFrozen(*stack))
				addTarget(stack->unitId());
	}
	else if(state && state->primaryTargetUnitId != HeroOrderState::INVALID_UNIT_ID)
	{
		addTarget(state->primaryTargetUnitId);
		if(state->secondaryTargetUnitId != HeroOrderState::INVALID_UNIT_ID)
			addTarget(state->secondaryTargetUnitId);
	}
	else if(!action.target.empty())
	{
		for(const auto & target : action.target)
			if(target.unitValue >= 0)
				addTarget(static_cast<uint32_t>(target.unitValue));
	}
	else
	{
		for(const auto * unit : getBattle()->battleAliveUnits())
			if(getBattle()->battleGetOwner(unit) == getBattle()->sideToPlayer(action.side)
				&& !unit->isGhost() && !unit->isTurret()
				&& !unit->hasBonusOfType(BonusType::SIEGE_WEAPON)
				&& unit->unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER)
				addTarget(unit->unitId());
	}

	const auto hero = action.side == BattleSide::DEFENDER ? defendingHero : attackingHero;
	if(hero)
	{
		heroOrderGesture = std::make_unique<HeroOrderGestureAnimation>(*this, hero,
			[this]() { heroOrderGesture.reset(); });
		stacksController->addNewAnim(heroOrderGesture.get());
	}
	if(!targets.empty())
		effectsController->displayAnimation(AnimationPath::builtin(animation), AudioPath::builtin(effect->sound), targets, effect->transparency);
}
