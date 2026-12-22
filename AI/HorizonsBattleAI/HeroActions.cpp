#include "StdInc.h"
#include "HeroActions.h"
#include "DecisionCensus.h"
#include "BeastValuations.h"
#include "RejectionRecovery.h"
#include "FocusMagicTactics.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/ConsecratedArmsChoice.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/NewHorizonsCrisisCommand.h"
#include "../../lib/battle/NewHorizonsPuppetMaster.h"
#include "../../lib/battle/NewHorizonsShadowGift.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/MagicHitForCast.h"
#include "../../lib/spells/MirrorScales.h"
#include "../../lib/spells/SpellBonusProvenance.h"
#include "../../lib/battle/resistance/ResistanceAttack.h"
#include "../../lib/battle/resistance/ResistanceEffects.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsMagicArrow.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"
#include "../../lib/spells/effects/Effect.h"
#include "../../lib/CCreatureHandler.h"

namespace
{
struct Offer
{
	std::optional<BattleAction> best;
	double score = 0;
	const std::set<HeroCommand> * refusedOrders = nullptr;
	horizonsCombat::DecisionCensus * census = nullptr;

	void consider(BattleAction action, double value)
	{
		if(refusedOrders && action.actionType == EActionType::HERO_COMMAND && refusedOrders->contains(action.command))
			return;
		if(census)
			census->scored(action, value);
		if(value > score)
		{
			score = value;
			best = std::move(action);
		}
	}
};

/// Every Order an older or current rule set can offer, for the debug record.
constexpr std::array LISTED_ORDERS{HeroCommand::CHARGE, HeroCommand::HOLD_THE_LINE, HeroCommand::FOCUS_FIRE, HeroCommand::RIPOSTE,
	HeroCommand::BRACE, HeroCommand::FEINT, HeroCommand::VANGUARD, HeroCommand::SECOND_WIND, HeroCommand::PROTECT, HeroCommand::FLANK};

double strength(const battle::Unit & unit)
{
	return horizonsCombat::healthValue(unit, unit.getAvailableHealth());
}

void orders(Offer & result, const CPlayerBattleCallback & battle, const CStack & actor, const BattleAction & stackAction)
{
	if(!battle.battleUsesHeroCommands())
		return;
	const auto side = battle.battleGetMySide();
	if(result.census && result.census->enabled())
		for(const auto command : LISTED_ORDERS)
			if(battle.battleCanBeginHeroCommand(side, command))
				result.census->reached("order:" + heroCommands::key(command), horizonsCombat::DecisionCensus::LEGAL);
	const bool striking = stackAction.actionType == EActionType::WALK_AND_ATTACK;
	const bool shooting = stackAction.actionType == EActionType::SHOOT;
	const bool advancing = stackAction.actionType == EActionType::WALK;
	const double active = strength(actor);
	if(battle.battleCanUseHeroCommand(side, HeroCommand::CHARGE))
	{
		// The ordinary melee hit must follow at least three hexes of travel.
		// Other stacks can use this side-wide Order later in the same round.
		constexpr unsigned minimumTravel = 3;
		double charge = 0;
		if(striking && !stackAction.target.empty())
		{
			const auto landing = stackAction.target.front().hexValue;
			if(landing.isAvailable() && landing != actor.getPosition())
			{
				const auto reach = battle.getReachability(&actor);
				const auto steps = reach.distances[landing.toInt()];
				if(steps >= minimumTravel && steps < ReachabilityInfo::INFINITE_DIST)
					charge += active * 0.13;
			}
		}
		const auto enemies = battle.battleAliveUnits(CBattleInfoEssentials::otherSide(side));
		for(const auto * ally : battle.battleAliveUnits(side))
		{
			if(ally == &actor || !ally->willMove() || !ally->getPosition().isAvailable()
				|| !ally->isMeleeAttacker() || battle.battleCanShoot(ally))
				continue;
			const auto reach = battle.getReachability(ally);
			const auto landings = battle.battleGetAvailableHexes(reach, ally, false);
			const bool approaches = std::ranges::any_of(enemies, [&](const auto * enemy)
			{
				if(!battle.battleCanAttackUnitAction(ally, enemy) || !enemy->getPosition().isAvailable())
					return false;
				BattleHex landing;
				const auto steps = reach.distToNearestNeighbour(ally, enemy, &landing);
				return steps >= minimumTravel && landing.isAvailable() && landings.contains(landing)
					&& battle.isMeleeAttackPossibleWithLongReach(ally, enemy, landing);
			});
			if(approaches)
				charge += strength(*ally) * 0.065;
		}
		result.consider(BattleAction::makeHeroCommand(side, HeroCommand::CHARGE), charge);
	}
	for(const auto & [command, weight] : std::initializer_list<std::pair<HeroCommand, double>>{
		{HeroCommand::HOLD_THE_LINE, shooting ? 0.08 : 0.04},
		{HeroCommand::RIPOSTE, striking ? 0.09 : 0.03}, {HeroCommand::BRACE, !advancing && !shooting ? 0.07 : 0.03},
		{HeroCommand::VANGUARD, advancing ? 0.09 : 0.02}, {HeroCommand::FEINT, striking ? 0.06 : 0.03}})
		if(battle.battleCanUseHeroCommand(side, command))
			result.consider(BattleAction::makeHeroCommand(side, command), active * weight);

	for(const auto command : {HeroCommand::FOCUS_FIRE, HeroCommand::FLANK, HeroCommand::SECOND_WIND, HeroCommand::PROTECT})
	{
		const auto candidates = battle.battleGetHeroCommandTargets(side, command);
		for(const auto id : candidates)
		{
			const auto * target = battle.battleGetUnitByID(id);
			if(!target)
				continue;
			if(command == HeroCommand::PROTECT)
			{
				for(const auto ward : candidates)
				{
					const auto * protectedUnit = battle.battleGetUnitByID(ward);
					if(id != ward && protectedUnit && battle.battlePrepareHeroOrderState(side, command, {id, ward}))
						result.consider(BattleAction::makePairedHeroCommand(side, command, id, ward),
							std::min(strength(*target), strength(*protectedUnit)) * (protectedUnit->isShooter() ? 0.09 : 0.045));
				}
				continue;
			}
			if(!battle.battlePrepareHeroOrderState(side, command, {id})
				&& !(command == HeroCommand::FOCUS_FIRE && battle.battleCanConfirmHeroCommand(side, command, id)))
				continue;
			const double value = command == HeroCommand::SECOND_WIND ? strength(*target) * 0.14
				: std::min(strength(*target), active) * ((shooting && command == HeroCommand::FOCUS_FIRE) ? 0.14 : 0.065);
			result.consider(BattleAction::makeTargetedHeroCommand(side, command, id), value);
		}
	}
}

double durationWeight(const CSpell & spell)
{
	switch(spell.getId().getNum())
	{
	case SpellID::BLIND: return 0.30;
	case SpellID::SLOW: case SpellID::HASTE: case SpellID::PRAYER: return 0.16;
	case SpellID::BLESS: case SpellID::CURSE: case SpellID::SHIELD: case SpellID::AIR_SHIELD:
	case SpellID::BLOODLUST: case SpellID::PRECISION: case SpellID::STONE_SKIN: case SpellID::WEAKNESS:
	case SpellID::COUNTERSTRIKE: case SpellID::FORGETFULNESS: return 0.10;
	default: break;
	}
	const auto key = spell.getJsonKey();
	if(key == "new-horizons:entangle" || key == "new-horizons:frailty" || key == "new-horizons:holyArmor"
		|| key == "new-horizons:heavenlyGale" || key == "new-horizons:crusade" || key == "new-horizons:shieldOfChaos"
		|| key == "new-horizons:guardianSpirit" || key == "new-horizons:hexOfPain")
		return 0.16;
	return 0;
}

/// The share of a hostile magical effect that lands on the unit. Under the
/// Resistance rules nothing rolls: Magic Resistance shrinks the effect, after the
/// caster's penetration and Insistent floor, as the server applies it.
double effectShareLanding(const CPlayerBattleCallback & battle, const spells::Mechanics & mechanics, const battle::Unit & unit)
{
	if(!mechanics.isNegativeSpell() || !mechanics.isMagicalEffect())
		return 1.0;
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules()))
		return 1.0 - std::clamp(battle.battleGetMagicResistanceBasisPoints(&unit), 0, 10000) / 10000.0;
	const auto caster = mechanics.getCasterColor();
	const auto cast = spells::effectCastFor(mechanics, battle, caster, mechanics.getSpellId(), mechanics.getSpellId());
	if(cast.beneficial || !cast.magical || battle.battleGetOwner(&unit) == caster)
		return 1.0;
	return 1.0 - resistance::effectBasisPoints(resistance::shownMagicResistance(battle, unit).value_or(0),
		cast.penetrationBasisPoints, cast.floorPercent) / 10000.0;
}

double affectedValue(const CPlayerBattleCallback & battle, const CStack & actor, const CSpell & spell,
	const spells::Mechanics & mechanics, const battle::Target & aim, double weight)
{
	double score = 0;
	auto recipients = mechanics.getAffectedStacks(aim);
	// Mirror Scales turn a single-target hero spell onto the bearer's nearest
	// enemy, one of the caster's own stacks: score the stack it really lands on.
	if(!aim.empty() && aim.front().unitValue)
		if(const auto * turned = newHorizonsMirrorScales::turnedTo(mechanics, *aim.front().unitValue))
		{
			const auto * receiver = battle.battleGetStackByID(turned->unitId());
			recipients = receiver ? std::vector<const CStack *>{receiver} : std::vector<const CStack *>{};
		}
	for(const auto * unit : recipients)
	{
		const bool friendly = battle.battleMatchActionController(&actor, unit, true);
		// Damage carries its Magic Resistance in the projected amount already.
		const double chance = spell.isDamage() ? (mechanics.isNegativeSpell() && mechanics.isMagicalEffect()
			? 1.0 - std::clamp(battle.battleGetMagicResistanceBasisPoints(unit), 0, 10000) / 10000.0 : 1.0)
			: effectShareLanding(battle, mechanics, *unit);
		if(spell.isDamage())
		{
			const auto amount = std::clamp<int64_t>(mechanics.adjustEffectValue(unit), 0, unit->getAvailableHealth());
			score += chance * horizonsCombat::healthValue(*unit, amount) * (friendly ? -1 : 1);
		}
		else if(spell.getId() == SpellID(SpellID::CURE) && friendly)
			score += horizonsCombat::healthValue(*unit, std::min(unit->getSurvivingMissingHealth(), mechanics.getTargetAwareEffectValue(unit)));
		else if(weight > 0 && !unit->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(spell.getId())))
			score += chance * strength(*unit) * weight * (friendly == spell.isPositive() ? 1 : -1);
	}
	return score;
}

bool raisesCreatures(const CSpell & spell)
{
	return spell.getId() == SpellID::RESURRECTION || spell.getId() == SpellID::ANIMATE_DEAD
		|| spell.getJsonKey() == "new-horizons:reanimate";
}

bool summonsCreatures(const CSpell & spell)
{
	const auto id = spell.getId();
	const auto key = spell.getJsonKey();
	return (id.getNum() >= SpellID::SUMMON_FIRE_ELEMENTAL && id.getNum() <= SpellID::SUMMON_AIR_ELEMENTAL)
		|| key == "new-horizons:summonTrolls" || key == "new-horizons:elementalConvergence" || key == "new-horizons:livingArmor";
}

double reinforcementValue(spells::BattleCast & cast, const battle::Target & aim, const CSpell & spell)
{
	const auto mechanics = cast.mechanicsForTarget(aim);
	const auto canonical = mechanics->canonicalizeTarget(aim);
	spells::effects::SpellEffectValue estimate;
	mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		const auto recipients = effect.transformTarget(mechanics.get(), aim, canonical);
		if(!recipients.empty())
			estimate += effect.getHealthChange(mechanics.get(), recipients);
		return false;
	});
	if(estimate.unitType)
	{
		if(summonsCreatures(spell))
			return 0.52 * estimate.unitsDelta * estimate.unitType->getAIValue();
		return double(estimate.hpDelta) * estimate.unitType->getAIValue() / std::max(1, estimate.unitType->getBaseHitPoints());
	}
	if(raisesCreatures(spell) && !aim.empty() && aim.front().unitValue)
		return horizonsCombat::healthValue(*aim.front().unitValue, estimate.hpDelta);
	// The classic elemental effect exposes a creature count through its power formula.
	if(spell.getId().getNum() >= SpellID::SUMMON_FIRE_ELEMENTAL && spell.getId().getNum() <= SpellID::SUMMON_AIR_ELEMENTAL)
	{
		const auto raw = mechanics->calculateRawEffectValue(0, mechanics->getEffectPower());
		const auto count = mechanics->applySpecificSpellBonus(mechanics->scaleSpellPowerComponentWithCoefficientBasisPoints(raw,
			mechanics->getEffectPowerDivisor(), mechanics->getSpellPowerCoefficientBasisPoints()));
		const CreatureID elemental(CreatureID::decode(spell.getJsonKey()));
		return elemental.hasValue() ? std::max<int64_t>(0, count) * 0.52 * elemental.toCreature()->getAIValue() : 0.0;
	}
	return 0;
}

double sacrificeValue(const CPlayerBattleCallback & battle, const CStack & actor, const spells::Mechanics & mechanics,
	const battle::Unit & subject)
{
	const auto paid = newHorizonsShadowGift::getSacrificeHealthAmount(subject.getShadowGiftCurrentHealth(),
		mechanics.getShadowGiftSacrificeCostBasisPoints());
	if(paid <= 0 || paid >= subject.getShadowGiftCurrentHealth() || paid >= subject.getShadowGiftMaximumHealth())
		return 0;
	double bestStrike = 0;
	for(const auto * enemy : battle.battleAliveUnits())
	{
		if(!battle.battleMatchActionController(&actor, enemy) || !enemy->getPosition().isAvailable())
			continue;
		const bool shot = battle.battleCanShootAction(&subject, enemy->getPosition());
		if(!shot && (!battle.battleCanAttackUnitAction(&subject, enemy)
			|| BattleHex::getDistance(subject.getPosition(), enemy->getPosition()) > static_cast<int>(subject.getMovementRange(0)) + 1))
			continue;
		const auto damage = battle.battleEstimateDamage(BattleAttackInfo(&subject, enemy, 0, shot));
		bestStrike = std::max(bestStrike, horizonsCombat::healthValue(*enemy,
			std::min<double>(enemy->getAvailableHealth(), (damage.damage.min + damage.damage.max) * 0.5)));
	}
	return bestStrike * (subject.willMove() ? 2.0 : 1.3) * mechanics.getShadowGiftDamageBonusBasisPoints() / 10000.0
		- horizonsCombat::healthValue(subject, paid);
}

void selectedVariant(Offer & result, const CPlayerBattleCallback & battle, const CGHeroInstance & hero,
	const CStack & actor, const CSpell & spell, int charge, int sacrifice, bool massSlow)
{
	spells::BattleCast cast(&battle, &hero, spells::Mode::HERO, &spell);
	cast.setOvercharge(charge);
	cast.setShadowGiftSacrificePercent(sacrifice);
	cast.setMassSlow(massSlow);
	const auto mechanics = spell.battleMechanics(&cast);
	auto consider = [&](const battle::Target & aim)
	{
		if(!mechanics->canBeCastAt(aim))
			return;
		const int cost = mechanics->getTargetAwareManaCost(aim);
		if(cost > hero.getManaAvailable())
			return;
		const double benefit = sacrifice ? sacrificeValue(battle, actor, *mechanics, *aim.front().unitValue)
			: affectedValue(battle, actor, spell, *mechanics, aim, durationWeight(spell));
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = battle.battleGetMySide();
		action.spell = spell.getId();
		action.spellOvercharge = charge;
		action.spellShadowGiftSacrificePercent = sacrifice;
		action.spellMassSlow = massSlow;
		action.setTarget(aim);
		result.consider(std::move(action), benefit - cost * (2LL * cost > hero.getManaAvailable() ? 3.0 : 1.0));
	};
	if(massSlow)
		consider({battle::Destination(BattleHex::INVALID)});
	else
		for(const auto * unit : battle.battleAliveUnits())
			if(unit->getPosition().isAvailable() && battle.battleMatchActionController(&actor, unit, sacrifice != 0))
				consider({battle::Destination(unit)});
}

void spellsForHero(Offer & result, const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const CStack & actor)
{
	const auto side = battle.battleGetMySide();
	if(battle.battleCanCastSpell(&hero, spells::Mode::HERO) != ESpellCastProblem::OK)
		return;
	for(const auto & registered : LIBRARY->spellh->objects)
	{
		const auto * spell = registered.get();
		if(!spell || !spell->isCombat() || !hero.canCastThisSpell(spell))
			continue;
		if(result.census && result.census->enabled())
			result.census->reached(spell->getJsonKey(), spell->canBeCast(&battle, spells::Mode::HERO, &hero)
				? horizonsCombat::DecisionCensus::LEGAL : horizonsCombat::DecisionCensus::KNOWN);
		const auto id = spell->getId();
		const auto & rules = battle.getBattle()->getMagicRules();
		if(spell->getJsonKey() == newHorizonsShadowGift::SPELL_ID && newHorizonsMagic::shadowGiftEnabled(rules, id))
		{
			for(const int tier : {10, 20, 30})
				selectedVariant(result, battle, hero, actor, *spell, 0, tier, false);
			continue;
		}
		if(id == SpellID::MAGIC_ARROW && newHorizonsMagic::magicArrowOverchargeEnabled(rules, id))
		{
			const int power = newHorizonsMagic::requiresMagicArrowChargeRules(rules)
				? hero.getPrimSkillLevel(PrimarySkill::SPELL_POWER) : hero.getEffectPower(spell);
			const int maxCharge = newHorizonsMagic::magicArrowMaxOvercharge(rules, id, power,
				newHorizonsMagic::magicArrowOverchargeModifiers(&hero));
			for(int charge = 1; charge <= maxCharge; ++charge)
				selectedVariant(result, battle, hero, actor, *spell, charge, 0, false);
		}
		if(id == SpellID::SLOW && !newHorizonsMagic::hasDistinctMassSlow(rules) && !battle.battleWasTemporalFieldUsed(side)
			&& hero.hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.temporalField"))
			selectedVariant(result, battle, hero, actor, *spell, 0, 0, true);
		const double weight = durationWeight(*spell);
		const bool healing = id == SpellID(SpellID::CURE);
		const bool revive = raisesCreatures(*spell);
		const bool summon = summonsCreatures(*spell);
		const bool focus = spell->getJsonKey() == newHorizonsFocusMagic::SPELL;
		if(!spell->isDamage() && !healing && weight == 0 && !revive && !summon && !focus)
			continue;
		spells::BattleCast cast(&battle, &hero, spells::Mode::HERO, spell);
		auto mechanics = spell->battleMechanics(&cast);
		const auto types = mechanics->getTargetTypes();
		if(types.size() != 1 || (types.front() != spells::AimType::CREATURE && types.front() != spells::AimType::NOTHING
			&& types.front() != spells::AimType::LOCATION))
			continue;
		// Choose only single-step casts. Obstacles and sacrifices require dedicated wire choices.
		if(id == SpellID(SpellID::FIRE_WALL) || id == SpellID(SpellID::LAND_MINE) || id == SpellID(SpellID::QUICKSAND))
			continue;
		auto scoreAim = [&](const battle::Target & aim)
		{
			if(!mechanics->canBeCastAt(aim))
				return;
			const auto cost = mechanics->getTargetAwareManaCost(aim);
			if(cost > hero.getManaAvailable())
				return;
			double score = revive || summon ? reinforcementValue(cast, aim, *spell)
				: affectedValue(battle, actor, *spell, *mechanics, aim, weight);
			if(focus)
			{
				const auto * target = aim.empty() || !aim.front().unitValue ? nullptr
					: battle.battleGetStackByID(aim.front().unitValue->unitId());
				if(!target || !battle.battleMatchActionController(&actor, target, true))
					return;
				score = horizonsCombat::focusMagicValue(battle, hero, actor, *target, id);
			}
			if(summon && score > 0 && !aim.empty() && aim.front().hexValue.isAvailable())
			{
				int nearest = GameConstants::BFIELD_WIDTH;
				for(const auto * enemy : battle.battleAliveUnits(CBattleInfoEssentials::otherSide(side)))
					if(enemy->getPosition().isAvailable())
						nearest = std::min(nearest, int(BattleHex::getDistance(aim.front().hexValue, enemy->getPosition())));
				score *= 1.0 + 0.20 / std::max(nearest, 1);
			}
			// Keeping a small mana pool has campaign value even when no Order is available.
			score -= cost * (cost * 2 > hero.getManaAvailable() ? 3.0 : 1.0);
			BattleAction action;
			action.actionType = EActionType::HERO_SPELL;
			action.stackNumber = -1;
			action.spell = id;
			action.side = side;
			if(aim.empty()) action.aimToHex(BattleHex::INVALID);
			else action.setTarget(aim);
			result.consider(std::move(action), score);
		};
		if(types.front() == spells::AimType::NOTHING)
			scoreAim({battle::Destination(BattleHex::INVALID)});
		else if(types.front() == spells::AimType::LOCATION && spell->isDamage())
		{
			// Ground-targeted spells can cover multiple stacks from an empty centre.
			// The spell mechanics determine the footprint, immunities and friendly fire.
			for(int index = 0; index < GameConstants::BFIELD_SIZE; ++index)
			{
				const BattleHex centre(index);
				if(centre.isAvailable())
					scoreAim({battle::Destination(centre)});
			}
		}
		else if(summon && types.front() == spells::AimType::LOCATION)
		{
			// Test legal placement near each enemy and along the caster's front.
			// A summoning spell can require an empty location even when every unit is otherwise targetable.
			BattleHexArray placements;
			for(const auto * unit : battle.battleAliveUnits())
				if(unit->getPosition().isAvailable())
					placements.insert(unit->getPosition().getNeighbouringTiles());
			for(const auto hex : placements)
				if(!battle.battleGetUnitByPos(hex, true))
					scoreAim({battle::Destination(hex)});
		}
		else
			for(const auto * target : battle.battleGetStacks(CBattleInfoEssentials::MINE_AND_ENEMY, !revive))
			{
				if(!target->getPosition().isAvailable())
					continue;
				if(types.front() == spells::AimType::CREATURE)
					scoreAim({battle::Destination(target)});
				else
					scoreAim({battle::Destination(target->getPosition())});
			}
	}
}
}

std::optional<BattleAction> horizonsCombat::creatureAction(const CPlayerBattleCallback & battle, const CStack & actor, double alternative)
{
	if(!actor.canCast() || actor.hasBonusOfType(BonusType::RANDOM_SPELLCASTER))
		return std::nullopt;
	Offer choices;
	choices.score = alternative;
	const auto abilities = actor.getBonuses(Selector::type()(BonusType::SPELLCASTER));
	newHorizonsPuppetMaster::ActionControllerCaster caster(&actor, battle.battleGetActionController(&actor));
	for(const auto & ability : *abilities)
	{
		if(ability->parameters)
			continue;
		const auto id = ability->subtype.as<SpellID>();
		const auto * spell = id.hasValue() ? id.toSpell() : nullptr;
		if(!spell || !spell->isCombat())
			continue;
		const auto weight = durationWeight(*spell);
		const bool revive = raisesCreatures(*spell);
		if(!spell->isDamage() && !revive && weight == 0 && id != SpellID(SpellID::CURE))
			continue;
		spells::BattleCast cast(&battle, &caster, spells::Mode::CREATURE_ACTIVE, spell);
		int level = ability->val;
		if(spell->getLevel() > 0)
			level = std::max(level, actor.valOfBonuses(BonusType::MAGIC_SCHOOL_SKILL, BonusSubtypeID(SpellSchool::ANY)));
		cast.setSpellLevel(level);
		auto mechanics = spell->battleMechanics(&cast);
		if(mechanics->getTargetTypes() != std::vector<spells::AimType>{spells::AimType::CREATURE})
			continue;
		for(const auto * target : battle.battleGetStacks(CBattleInfoEssentials::MINE_AND_ENEMY, !revive))
		{
			if(revive && !battle.battleMatchActionController(&actor, target, true))
				continue;
			const battle::Target aim{battle::Destination(target)};
			if(!mechanics->canBeCastAt(aim))
				continue;
			const double value = revive ? reinforcementValue(cast, aim, *spell)
				: affectedValue(battle, actor, *spell, *mechanics, aim, weight);
			choices.consider(BattleAction::makeCreatureSpellcast(&actor, aim, id), value);
		}
	}
	if(auto devour = devourChoice(battle, actor))
		choices.consider(std::move(devour->first), devour->second);
	return choices.best;
}

bool horizonsCombat::orderRequired(const CPlayerBattleCallback & battle)
{
	const auto side = battle.battleGetMySide();
	return battle.battleHasPendingPreCombatOrder(side) || battle.battleHasPendingDoubleCommand(side)
		|| battle.getBattle()->getCrisisCommandState().chooser() == side;
}

std::optional<BattleAction> horizonsCombat::heroAction(const CPlayerBattleCallback & battle, const CStack & actor,
	const BattleAction & stackAction, bool useSpells, DecisionCensus * census)
{
	const auto * hero = battle.battleGetMyHero();
	if(!hero)
		return std::nullopt;
	Offer choices;
	choices.census = census;
	if(census)
		census->openHeroPrompt();
	if(orderRequired(battle))
		choices.score = -std::numeric_limits<double>::infinity();
	orders(choices, battle, actor, stackAction);
	if(useSpells && !orderRequired(battle))
		spellsForHero(choices, battle, *hero, actor);
	if(census)
		census->closeHeroPrompt(choices.best ? &*choices.best : nullptr);
	if(choices.best)
	{
		const auto request = consecratedArms::choiceRequest(battle, *choices.best);
		if(request.prayers && !request.recipients.empty())
		{
			choices.best->prayerRecipient = *std::max_element(request.recipients.begin(), request.recipients.end(),
				[&](auto left, auto right) { return strength(*battle.battleGetUnitByID(left)) < strength(*battle.battleGetUnitByID(right)); });
			choices.best->prayerChoices.push_back(static_cast<uint8_t>(consecratedArms::Prayer::DAUNTLESS_ASSAULT));
			if(request.prayers > 1)
				choices.best->prayerChoices.push_back(static_cast<uint8_t>(consecratedArms::Prayer::STEADFAST_SOUL));
		}
	}
	return choices.best;
}

std::optional<BattleAction> horizonsCombat::orderExcept(const CPlayerBattleCallback & battle, const CStack & actor,
	const std::set<HeroCommand> & refusedOrders)
{
	if(!battle.battleGetMyHero())
		return std::nullopt;
	Offer choices;
	choices.score = -std::numeric_limits<double>::infinity();
	choices.refusedOrders = &refusedOrders;
	orders(choices, battle, actor, BattleAction::makeDefend(&actor));
	return choices.best;
}
