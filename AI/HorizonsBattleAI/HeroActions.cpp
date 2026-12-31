#include "StdInc.h"
#include "HeroActions.h"
#include "CastFollowUps.h"
#include "DecisionCensus.h"
#include "BeastValuations.h"
#include "OrderForecast.h"
#include "RejectionRecovery.h"
#include "RoundOutlook.h"
#include "SpellAims.h"
#include "SpellForecast.h"
#include "FocusMagicTactics.h"
#include "LastTroops.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/ConsecratedArmsChoice.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/battle/MetamagicDoubleCast.h"
#include "../../lib/battle/NewHorizonsCrisisCommand.h"
#include "../../lib/battle/NewHorizonsPuppetMaster.h"
#include "../../lib/battle/NewHorizonsShadowGift.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/MirrorScales.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsPurify.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"
#include "../../lib/spells/SecondarySpellHits.h"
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
	/// Orders that cost nothing compete only with each other, and any gain is enough.
	bool ordersAreFree = false;
	std::optional<BattleAction> bestFreeOrder;
	double freeOrderScore = 0;

	void consider(BattleAction action, double value)
	{
		if(refusedOrders && action.actionType == EActionType::HERO_COMMAND && refusedOrders->contains(action.command))
			return;
		if(census)
			census->scored(action, value);
		if(ordersAreFree && action.actionType == EActionType::HERO_COMMAND && !heroCommands::isStance(action.command))
		{
			if(value > freeOrderScore)
			{
				freeOrderScore = value;
				bestFreeOrder = std::move(action);
			}
			return;
		}
		if(value > score)
		{
			score = value;
			best = std::move(action);
		}
	}
};

/// Built on first use: a hero with nothing to choose from costs no estimate.
class LazyOutlook
{
	const CPlayerBattleCallback & battle;
	const CStack & actor;
	std::optional<horizonsCombat::RoundOutlook> outlook;

public:
	LazyOutlook(const CPlayerBattleCallback & battle, const CStack & actor)
		: battle(battle), actor(actor)
	{
	}
	const horizonsCombat::RoundOutlook & get()
	{
		if(!outlook)
			outlook.emplace(battle, actor);
		return *outlook;
	}
};

double followUps(const CPlayerBattleCallback & battle, const CGHeroInstance & hero, LazyOutlook & outlook,
	const spells::Mechanics & mechanics, const battle::Target & aim, const horizonsCombat::CastPrice & price)
{
	return horizonsCombat::gainsFromCasting(hero) ? horizonsCombat::castFollowUps(battle, hero, outlook.get(), mechanics, aim, price) : 0;
}

void orders(Offer & result, const CPlayerBattleCallback & battle, const CStack & actor, const BattleAction & stackAction,
	LazyOutlook & outlook)
{
	if(!battle.battleUsesHeroCommands())
		return;
	const auto side = battle.battleGetMySide();
	bool any = false;
	for(const auto command : heroCommands::CANONICAL_COMMANDS)
		if(battle.battleCanBeginHeroCommand(side, command))
		{
			any = true;
			if(result.census && result.census->enabled())
				result.census->reached("order:" + heroCommands::key(command), horizonsCombat::DecisionCensus::LEGAL);
		}
	if(any)
		for(auto & [order, value] : horizonsCombat::orderForecasts(battle, actor, outlook.get(), stackAction))
			result.consider(std::move(order), value);
}

/// Lasting spells as creatures cast them, weighed by the target's own worth.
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
	return 0;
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
			: horizonsCombat::effectShareLanding(battle, mechanics, *unit);
		if(spell.isDamage())
		{
			const auto amount = std::clamp<int64_t>(mechanics.adjustEffectValue(unit), 0, unit->getAvailableHealth());
			score += chance * horizonsCombat::healthValue(*unit, amount) * (friendly ? -1 : 1);
		}
		else if(spell.getId() == SpellID(SpellID::CURE) && friendly)
			score += horizonsCombat::healthValue(*unit, std::min(unit->getSurvivingMissingHealth(), mechanics.getTargetAwareEffectValue(unit)));
		else if(weight > 0 && !unit->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(spell.getId())))
			score += chance * horizonsCombat::armyValue(*unit) * weight * (friendly == spell.isPositive() ? 1 : -1);
	}
	if(const auto second = secondarySpellHits::forecast(mechanics, aim))
		if(const auto * unit = battle.battleGetUnitByID(second->recipient))
			score += horizonsCombat::healthValue(*unit, std::clamp<int64_t>(second->damage, 0, unit->getAvailableHealth()));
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
	return id.getNum() >= SpellID::SUMMON_FIRE_ELEMENTAL && id.getNum() <= SpellID::SUMMON_AIR_ELEMENTAL;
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

/// The value of one Mana beside the value a cast wins. Keeping a small pool has campaign value even without an Order.
constexpr double MANA_POINT_VALUE = 2.0;
constexpr double LARGE_CAST_FACTOR = 3.0;
}

/// The price of a cast. It is higher for a cast that takes more than half of the hero's Mana.
double horizonsCombat::manaPrice(const CGHeroInstance & hero, int cost)
{
	return cost * MANA_POINT_VALUE * (2LL * cost > hero.getManaAvailable() ? LARGE_CAST_FACTOR : 1.0);
}

namespace
{
using horizonsCombat::manaPrice;

void selectedVariant(Offer & result, const CPlayerBattleCallback & battle, const CGHeroInstance & hero,
	const CStack & actor, const CSpell & spell, LazyOutlook & outlook, int sacrifice, bool massSlow)
{
	spells::BattleCast cast(&battle, &hero, spells::Mode::HERO, &spell);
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
		action.spellShadowGiftSacrificePercent = sacrifice;
		action.spellMassSlow = massSlow;
		action.setTarget(aim);
		result.consider(std::move(action), benefit + followUps(battle, hero, outlook, *mechanics, aim, {benefit, cost}) - manaPrice(hero, cost));
	};
	if(massSlow)
		consider({battle::Destination(BattleHex::INVALID)});
	else
		for(const auto * unit : battle.battleAliveUnits())
			if(unit->getPosition().isAvailable() && battle.battleMatchActionController(&actor, unit, sacrifice != 0))
				consider({battle::Destination(unit)});
}

void forecastSpell(Offer & result, const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const CStack & actor,
	const CSpell & spell, LazyOutlook & outlook)
{
	spells::BattleCast cast(&battle, &hero, spells::Mode::HERO, &spell);
	const auto mechanics = spell.battleMechanics(&cast);
	const double shown = horizonsCombat::shownStrength(battle, hero, spell);
	for(const auto & aim : horizonsCombat::spellAims(battle, outlook.get(), hero, spell, *mechanics, shown))
	{
		BattleAction action;
		action.actionType = EActionType::HERO_SPELL;
		action.side = battle.battleGetMySide();
		action.spell = spell.getId();
		if(newHorizonsPurify::enabled(battle.getBattle()->getMagicRules(), spell.getId()))
		{
			action.spellPurifyChoices = horizonsCombat::purifyChoices(battle, hero, aim.front().hexValue);
			cast.setPurifyChoices(action.spellPurifyChoices);
		}
		mechanics->setStormOfDaggersTargetCount(static_cast<int32_t>(aim.size()));
		if(!mechanics->canBeCastAt(aim) || horizonsCombat::killsLastTroops(battle, *mechanics, aim))
			continue;
		const int cost = mechanics->getTargetAwareManaCost(aim);
		if(cost > hero.getManaAvailable())
			continue;
		const double effect = horizonsCombat::spellForecast({battle, actor, &hero, spell, outlook.get(), *mechanics, aim, shown});
		const double benefit = effect + followUps(battle, hero, outlook, *mechanics, aim, {effect, cost});
		if(spell.getId() == SpellID(SpellID::FIRE_WALL) && aim.size() > 1)
		{
			// The action names one end of the line and its direction.
			action.spellFireWallDirection = BattleHex::mutualPosition(aim[0].hexValue, aim[1].hexValue);
			action.setTarget({aim.front()});
		}
		else
			action.setTarget(aim);
		result.consider(std::move(action), benefit - manaPrice(hero, cost));
	}
}

/// An open Double Cast offer makes the hero able to cast, but not to repeat the first spell. The
/// server asks the same question of the request.
bool refusedAsFollowUp(const CPlayerBattleCallback & battle, BattleSide side, SpellID spell)
{
	BattleAction request;
	request.actionType = EActionType::HERO_SPELL;
	request.side = side;
	request.spell = spell;
	return metamagicDoubleCast::actionRefusal(battle, request).has_value();
}

void spellsForHero(Offer & result, const CPlayerBattleCallback & battle, const CGHeroInstance & hero, const CStack & actor,
	LazyOutlook & outlook)
{
	const auto side = battle.battleGetMySide();
	if(battle.battleCanCastSpell(&hero, spells::Mode::HERO) != ESpellCastProblem::OK)
		return;
	for(const auto & registered : LIBRARY->spellh->objects)
	{
		const auto * spell = registered.get();
		if(!spell || !spell->isCombat() || !hero.canCastThisSpell(spell) || refusedAsFollowUp(battle, side, spell->getId()))
			continue;
		if(result.census && result.census->enabled())
			result.census->reached(spell->getJsonKey(), spell->canBeCast(&battle, spells::Mode::HERO, &hero)
				? horizonsCombat::DecisionCensus::LEGAL : horizonsCombat::DecisionCensus::KNOWN);
		const auto id = spell->getId();
		const auto & rules = battle.getBattle()->getMagicRules();
		if(spell->getJsonKey() == newHorizonsShadowGift::SPELL_ID && newHorizonsMagic::shadowGiftEnabled(rules, id))
		{
			for(const int tier : {10, 20, 30})
				selectedVariant(result, battle, hero, actor, *spell, outlook, tier, false);
			continue;
		}
		if(id == SpellID::SLOW && !newHorizonsMagic::hasDistinctMassSlow(rules) && !battle.battleWasTemporalFieldUsed(side)
			&& hero.hasActivePerk("new-horizons:sorceryMagic", "new-horizons:sorceryMagic.temporalField"))
			selectedVariant(result, battle, hero, actor, *spell, outlook, 0, true);
		if(horizonsCombat::hasForecast(*spell))
		{
			if(hero.getManaAvailable() > 0 && spell->canBeCast(&battle, spells::Mode::HERO, &hero))
				forecastSpell(result, battle, hero, actor, *spell, outlook);
			continue;
		}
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
		auto scoreAim = [&](const battle::Target & aim)
		{
			if(!mechanics->canBeCastAt(aim) || horizonsCombat::killsLastTroops(battle, *mechanics, aim))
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
			score += followUps(battle, hero, outlook, *mechanics, aim, {score, cost}) - manaPrice(hero, cost);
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

/// A creature that casts instead of walking to its prey makes one attack less.
static double postponedAttack(const CStack & actor, const horizonsCombat::RoundOutlook & outlook)
{
	const auto * own = outlook.of(&actor);
	if(!own || own->approach == 0 || actor.hasMovedThisActivation())
		return 0;
	return own->output * std::pow(outlook.persistence(), own->approach);
}

std::optional<BattleAction> horizonsCombat::creatureAction(const CPlayerBattleCallback & battle, const CStack & actor, double alternative)
{
	if(!actor.canCast() || actor.hasBonusOfType(BonusType::RANDOM_SPELLCASTER))
		return std::nullopt;
	Offer choices;
	choices.score = alternative;
	const auto abilities = actor.getBonuses(Selector::type()(BonusType::SPELLCASTER));
	newHorizonsPuppetMaster::ActionControllerCaster caster(&actor, battle.battleGetActionController(&actor));
	LazyOutlook outlook(battle, actor);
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
		const bool weighed = spell->isDamage() || revive || weight > 0 || id == SpellID(SpellID::CURE);
		if(!weighed && !hasForecast(*spell))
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
			const double value = !weighed ? spellForecast({battle, actor, nullptr, *spell, outlook.get(), *mechanics, aim,
					shownStrength(*mechanics, *target)}) - postponedAttack(actor, outlook.get())
				: revive ? reinforcementValue(cast, aim, *spell)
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

bool horizonsCombat::isFreeOrder(const CPlayerBattleCallback & battle, const BattleAction & action)
{
	if(action.actionType != EActionType::HERO_COMMAND)
		return false;
	const auto paying = battle.battleGetOrderActionAllowance(battle.battleGetMySide(), action.command);
	return paying && paying->source == HeroActionAllowanceState::GrantSource::CHAMPION_CLASS;
}

std::optional<BattleAction> horizonsCombat::heroAction(const CPlayerBattleCallback & battle, const CStack & actor,
	const BattleAction & stackAction, bool useSpells, double leastShare, DecisionCensus * census)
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
	else if(leastShare > 0)
		for(const auto * unit : battle.battleAliveUnits(battle.battleGetMySide()))
			choices.score += leastShare * armyValue(*unit);
	const auto paying = battle.battleGetOrderActionAllowance(battle.battleGetMySide());
	choices.ordersAreFree = paying && paying->source == HeroActionAllowanceState::GrantSource::CHAMPION_CLASS;
	LazyOutlook outlook(battle, actor);
	orders(choices, battle, actor, stackAction, outlook);
	// A free Order comes first; the hero is asked again for its action.
	if(choices.bestFreeOrder)
		choices.best = std::move(choices.bestFreeOrder);
	else if(useSpells && !orderRequired(battle))
		spellsForHero(choices, battle, *hero, actor, outlook);
	if(census)
		census->closeHeroPrompt(choices.best ? &*choices.best : nullptr);
	if(choices.best)
	{
		const auto request = consecratedArms::choiceRequest(battle, *choices.best);
		if(request.prayers && !request.recipients.empty())
		{
			choices.best->prayerRecipient = *std::max_element(request.recipients.begin(), request.recipients.end(),
				[&](auto left, auto right) { return horizonsCombat::armyValue(*battle.battleGetUnitByID(left)) < horizonsCombat::armyValue(*battle.battleGetUnitByID(right)); });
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
	LazyOutlook outlook(battle, actor);
	orders(choices, battle, actor, BattleAction::makeDefend(&actor), outlook);
	return choices.best;
}
