/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "PassiveDivineMandateProjection.h"
#include "ConsecratedArmsValue.h"
#include "FixedActionValue.h"
#include "LightSpellProtectionValue.h"
#include "HeroPurifyProjection.h"
#include "HypotheticBattle.h"
#include "../../lib/battle/PassiveDivineMandateSpellPool.h"
#include "../../lib/battle/PassiveDivineMandateInspiration.h"
#include "../../lib/battle/HeroOrderRecipients.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/SetStackEffect.h"
#include "../../lib/spells/BattleSpellMechanics.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/CurePhysicalAffliction.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsMetamagicEffects.h"
#include "../../lib/spells/NewHorizonsPurify.h"

namespace passiveDivineMandateAI
{
namespace
{
struct AutomaticProjectionContext
{
	const Environment * environment;
	const std::shared_ptr<HypotheticBattle> & postOrder;
	const CGHeroInstance * hero;
	BattleSide side;
	const spells::AutomaticHeroCastReceipt & receipt;
	const fixedActionValue::Reference & reference;
	const DamageCache & damage;
	int64_t friendlyHealth;
	float magicalThreat;
	float positiveEffectMultiplier;
};

std::optional<float> projectAutomaticOutcome(const AutomaticProjectionContext & context,
	const newHorizonsPassiveDivineMandate::SpellChoice & spell,
	const newHorizonsPassiveDivineMandate::TargetChoice & target, const std::string & kind)
{
	auto state = std::make_shared<HypotheticBattle>(context.environment, context.postOrder);
	const auto * definition = spell.spell.toSpell();
	const auto action = newHorizonsPassiveDivineMandate::automaticSpellAction(*state,
		context.side, spell.spell, target.aimUnitId);
	spells::BattleCast cast(state.get(), context.hero, spells::Mode::HERO, definition);
	cast.setAutomaticHeroCast(context.receipt);
	cast.setCureProjectionKind(kind);
	cast.setPurifyChoices(action.spellPurifyChoices);
	const auto aim = action.getTarget(state.get());
	const auto mechanics = cast.mechanicsForTarget(aim);
	if(!mechanics->canBeCastAt(aim)) return std::nullopt;
	mechanics->castEval(state->getServerCallback(), aim);
	if(spell.spell == newHorizonsPurify::spellID())
	{
		const auto resolved = heroSpellProjection::projectAutomaticPurifyEffects(*state, action, context.hero);
		if(!resolved) return std::nullopt;
		auto inspiration = newHorizonsPassiveDivineMandate::inspiringSpeedEffects(*state,
			context.side, context.receipt, *resolved);
		if(!inspiration.toAdd.empty()) state->getServerCallback()->apply(inspiration);
	}
	const auto common = context.reference.marginal(state, target.recipientUnitIds);
	if(!common) return std::nullopt;
	DamageCache cache(&context.damage);
	float protection = 0;
	const auto * family = spell.family.toSpell();
	if(!family) return std::nullopt;
	const auto key = family->getJsonKey();
	// Gale and Guardian physical protection is already repriced by the fixed attacks above.
	for(const auto id : target.recipientUnitIds)
	{
		const auto * before = context.postOrder->battleGetUnitByID(id);
		const auto * after = state->battleGetUnitByID(id);
		if(key == "new-horizons:holyArmor")
			protection += holyArmorMitigationValue(context.side, before, after, spell.family,
				context.friendlyHealth, context.magicalThreat, cache, state);
		else if(key == "new-horizons:divineRetribution")
			protection += divineRetributionThreatValue(before, after, context.side, *context.postOrder, state, spell.family, cache);
	}
	return *common + protection * context.positiveEffectMultiplier;
}
}

std::optional<float> projectedAcceptedOrderValue(const Environment * environment,
	const std::shared_ptr<HypotheticBattle> & postOrder, BattleSide side,
	const HeroOrderState & order, const DamageCache & damage, float positive, float negative, Workload * workload)
{
	if(workload) *workload = {};
	const auto policy = postOrder ? consecratedArms::capturePolicy(postOrder->battleGetFightingHero(side)) : consecratedArms::Policy{};
	if(policy.rank)
	{
		// All pool entries retain their mass. Missing future shield/control/magic
		// exposure is explicit partial knowledge, even when arithmetic succeeds.
		if(workload) workload->uncertainAutomaticBenefit = 1;
		return consecratedArmsAI::projectedValue(environment, postOrder, side, order, policy, damage, positive, negative);
	}
	return projectedValue(environment, postOrder, side, order, damage, positive, negative, workload);
}

std::optional<float> projectedValue(const Environment * environment,
	const std::shared_ptr<HypotheticBattle> & postOrder, BattleSide side,
	const HeroOrderState & order, const DamageCache & damage,
	float positiveEffectMultiplier, float negativeEffectMultiplier, Workload * workload)
{
	if(workload) *workload = {};
	if(!postOrder || !order.passiveDivineMandate) return 0.0f;
	const auto * hero = postOrder->battleGetFightingHero(side);
	if(!hero) return std::nullopt;
	const auto next = newHorizonsPassiveDivineMandate::afterAcceptedCast(*order.passiveDivineMandate,
		{postOrder->getPassiveDivineMandateUses(side)});
	if(!next) return 0.0f;
	spells::AutomaticHeroCastReceipt receipt{spells::AutomaticHeroCastKind::DIVINE_MANDATE, next->completedCasts};
	receipt.issuingOrder = order.command;
	receipt.issuingRound = order.issuedRound;
	if(order.passiveDivineMandate->has(newHorizonsPassiveDivineMandate::Perk::INSPIRING_LEADERSHIP))
		receipt.inspiringDuration = order.revision && order.command == HeroCommand::VANGUARD
			? std::clamp(order.revision->expiresAfterRound - order.issuedRound + 1, 1, 3) : 1;
	const auto recipients = heroCommands::recipientIds(*postOrder, side, order);
	const auto pool = newHorizonsPassiveDivineMandate::buildSpellPool(*postOrder, *hero, receipt, recipients);
	if(pool.empty()) return 0.0f;
	int64_t friendlyHealth = 0;
	std::vector<const battle::Unit *> enemies;
	for(const auto * unit : postOrder->battleGetAllUnits(false))
		if(unit && unit->alive())
		{
			if(postOrder->battleGetOwner(unit) == postOrder->sideToPlayer(side)) friendlyHealth += unit->getAvailableHealth();
			else enemies.push_back(unit);
		}
	const float magicalThreat = visibleCreatureSpellThreat(enemies, true);
	fixedActionValue::Reference reference(postOrder, postOrder->sideToPlayer(side), damage,
		positiveEffectMultiplier, negativeEffectMultiplier);
	const AutomaticProjectionContext context{environment, postOrder, hero, side, receipt, reference,
		damage, friendlyHealth, magicalThreat, positiveEffectMultiplier};
	bool uncertain = false;
	Workload measured;
	const auto expected = expectedOneDraw(pool, [&](const auto & spell, const auto & target) -> std::optional<float>
	{
		const auto * patient = postOrder->battleGetUnitByID(target.aimUnitId);
		auto kinds = newHorizonsMagic::cureEnabled(postOrder->getBattle()->getMagicRules(), spell.spell)
			? spells::curePhysical::eligibleKinds(postOrder->getBattle()->getMagicRules(), patient)
			: std::vector<std::string>{};
		if(kinds.empty())
			kinds.emplace_back();
		double sum = 0;
		for(const auto & kind : kinds)
		{
			const auto value = projectAutomaticOutcome(context, spell, target, kind);
			if(!value) return std::nullopt;
			sum += *value;
		}
		return static_cast<float>(sum / kinds.size());
	}, &measured);
	measured.uncertainAutomaticBenefit = uncertain ? 1 : 0;
	if(workload) *workload = measured;
	return expected;
}
}
