/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleActionsController.h"
#include "BattleInterface.h"
#include "BattleStacksController.h"
#include "../GameInstance.h"
#include "../../lib/CStack.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsNaturesWrath.h"
#include "../../lib/spells/NewHorizonsSpellAvailability.h"
#include "../../lib/spells/effects/Effect.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

/// The hop-by-hop forecast of Chain Lightning, Master Chain Lightning and
/// Nature's Wrath: the status bar line and the hop numbers on the battlefield.
namespace
{
bool chainLightningPreviewSpell(const CSpell * spell)
{
	return spell && (spell->getJsonKey() == "core:chainLightning"
		|| spell->getJsonKey() == "new-horizons:masterChainLightning"
		|| spell->getJsonKey() == newHorizonsNaturesWrath::SPELL_KEY);
}
}

const ChainLightningPreview & BattleActionsController::getChainLightningPreview() const
{
	return chainLightningPreview;
}

void BattleActionsController::invalidateChainLightningPreview()
{
	chainLightningPreview = {};
	chainLightningPreviewCacheKey.reset();
}

void BattleActionsController::updateChainLightningPreview(PossiblePlayerBattleAction action, const BattleHex & hoveredHex)
{
	if(action.get() != PossiblePlayerBattleAction::AIMED_SPELL_CREATURE || !hoveredHex.isValid())
	{
		invalidateChainLightningPreview();
		return;
	}

	const auto battle = owner.getBattle();
	const auto * battleState = battle ? battle->getBattle() : nullptr;
	const auto * spell = action.spell().toSpell();
	if(!battle || !battleState || !spell || !chainLightningPreviewSpell(spell))
	{
		invalidateChainLightningPreview();
		return;
	}

	const auto & savedRules = battleState->getMagicRules();
	if(!newHorizonsMagic::rulesActive(savedRules)
		|| savedRules["rulesetVersion"].Integer() != newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION
		|| !newHorizonsMagic::spellAllowedBySavedRoster(savedRules, action.spell()))
	{
		invalidateChainLightningPreview();
		return;
	}

	const auto mode = getCurrentCastMode();
	const auto * caster = getCurrentSpellcaster();
	const auto * heroCaster = mode == spells::Mode::HERO ? owner.currentHero() : nullptr;
	const CStack * creatureCaster = mode == spells::Mode::CREATURE_ACTIVE
		? (monsterCaster ? monsterCaster : owner.stacksController->getActiveStack()) : nullptr;
	if(!caster || (mode == spells::Mode::HERO && !heroCaster)
		|| (mode == spells::Mode::CREATURE_ACTIVE && !creatureCaster))
	{
		invalidateChainLightningPreview();
		return;
	}

	const auto * targetUnit = battle->battleGetUnitByPos(hoveredHex, false);
	if(!targetUnit)
	{
		invalidateChainLightningPreview();
		return;
	}

	ChainLightningPreviewCacheKey cacheKey;
	cacheKey.aimedHex = hoveredHex;
	cacheKey.spell = action.spell();
	cacheKey.session = castingSession;
	cacheKey.casterUnitId = creatureCaster ? creatureCaster->unitId() : 0;
	cacheKey.casterHeroId = heroCaster ? heroCaster->id : ObjectInstanceID::NONE;
	cacheKey.side = heroCaster ? battle->battleGetMySide() : creatureCaster->unitSide();
	cacheKey.round = battleState->getRound();
	cacheKey.mode = static_cast<int32_t>(mode);
	if(heroSpellToCast)
	{
		cacheKey.spellOvercharge = heroSpellToCast->spellOvercharge;
		cacheKey.spellSelectiveDispel = heroSpellToCast->spellSelectiveDispel;
		cacheKey.spellCureAffliction = heroSpellToCast->spellCureAffliction;
		cacheKey.spellCurePhysicalAffliction = heroSpellToCast->spellCurePhysicalAffliction;
		cacheKey.spellMassSlow = heroSpellToCast->spellMassSlow;
		cacheKey.spellShadowGiftSacrificePercent = heroSpellToCast->spellShadowGiftSacrificePercent;
	}

	if(chainLightningPreview.active && chainLightningPreviewCacheKey
		&& *chainLightningPreviewCacheKey == cacheKey)
		return;

	spells::Target aim;
	aim.emplace_back(hoveredHex);
	aim.emplace_back(targetUnit);

	spells::BattleCast cast(battle.get(), caster, mode, spell);
	if(heroSpellToCast && mode == spells::Mode::HERO)
	{
		cast.setOvercharge(heroSpellToCast->spellOvercharge);
		cast.setSelectiveDispel(heroSpellToCast->spellSelectiveDispel);
		cast.setCureAffliction(heroSpellToCast->spellCureAffliction);
		cast.setCurePhysicalAffliction(heroSpellToCast->spellCurePhysicalAffliction);
		cast.setMassSlow(heroSpellToCast->spellMassSlow);
		cast.setShadowGiftSacrificePercent(heroSpellToCast->spellShadowGiftSacrificePercent);
	}

	auto mechanics = spell->battleMechanics(&cast);
	if(!mechanics)
	{
		invalidateChainLightningPreview();
		return;
	}

	const auto canonicalTarget = mechanics->canonicalizeTarget(aim);
	ChainLightningPreview preview;
	preview.aimedHex = hoveredHex;
	preview.spell = action.spell();
	preview.castingSession = castingSession;
	preview.assumesNoResistance = true;
	bool foundDirectDamage = false;
	const bool naturesWrath = newHorizonsNaturesWrath::enabled(*mechanics);
	if(naturesWrath)
	{
		const auto recipients = newHorizonsNaturesWrath::route(*mechanics, targetUnit);
		for(size_t index = 0; index < recipients.size(); ++index)
		{
			const auto * unit = recipients[index].unitValue;
			ChainLightningRecipientPreview recipient;
			recipient.hopNumber = static_cast<int32_t>(index + 1);
			recipient.unitId = unit->unitId();
			recipient.position = unit->getPosition();
			recipient.occupiedHex = unit->doubleWide() ? unit->occupiedHex() : BattleHex::INVALID;
			recipient.friendly = mechanics->ownerMatches(unit, true);
			if(recipient.friendly)
			{
				if(mechanics->isReceptive(unit) && !unit->isInvincible())
				{
					const auto projected = unit->acquireState();
					auto healing = mechanics->applySpellBonus(
						newHorizonsNaturesWrath::hopPower(*mechanics, static_cast<int32_t>(index)), unit);
					projected->heal(healing, EHealLevel::HEAL, EHealPower::PERMANENT);
					recipient.projectedHealing = std::max<int64_t>(0,
						projected->getAvailableHealth() - unit->getAvailableHealth());
				}
			}
			else
			{
				recipient.projectedDamage = std::min(unit->getAvailableHealth(),
					newHorizonsNaturesWrath::damage(*mechanics, unit, static_cast<int32_t>(index)));
				const auto remaining = unit->getAvailableHealth() - recipient.projectedDamage;
				recipient.estimatedKills = unit->getCount()
					- (remaining + unit->getMaxHealth() - 1) / unit->getMaxHealth();
			}
			preview.recipients.push_back(std::move(recipient));
		}
		foundDirectDamage = true;
	}
	else mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		if(effect.name != "directDamage" || effect.indirect)
			return false;

		foundDirectDamage = true;
		const auto effectTarget = effect.transformTarget(mechanics.get(), aim, canonicalTarget);
		spells::Target prefix;
		prefix.reserve(effectTarget.size());
		int64_t previousCumulativeDamage = 0;
		int64_t previousCumulativeKills = 0;
		for(size_t index = 0; index < effectTarget.size(); ++index)
		{
			const auto & destination = effectTarget[index];
			prefix.push_back(destination);
			const auto value = effect.getHealthChange(mechanics.get(), prefix);
			const int64_t cumulativeDamage = std::max<int64_t>(0, -value.hpDelta);
			const int64_t cumulativeKills = std::max<int64_t>(0, -value.unitsDelta);
			if(destination.unitValue && destination.unitValue->alive())
			{
				ChainLightningRecipientPreview recipient;
				recipient.hopNumber = static_cast<int32_t>(index + 1);
				recipient.unitId = destination.unitValue->unitId();
				recipient.position = destination.unitValue->getPosition();
				recipient.occupiedHex = destination.unitValue->doubleWide()
					? destination.unitValue->occupiedHex() : BattleHex::INVALID;
				recipient.cumulativeDamage = cumulativeDamage;
				recipient.projectedDamage = std::max<int64_t>(0, cumulativeDamage - previousCumulativeDamage);
				recipient.estimatedKills = std::max<int64_t>(0, cumulativeKills - previousCumulativeKills);
				preview.recipients.push_back(std::move(recipient));
			}
			previousCumulativeDamage = cumulativeDamage;
			previousCumulativeKills = cumulativeKills;
		}
		return true;
	});

	if(!foundDirectDamage || preview.recipients.empty())
	{
		invalidateChainLightningPreview();
		return;
	}

	const auto headerTemplate = LIBRARY->generaltexth->translate(
		naturesWrath ? "new-horizons.combat.naturesWrath.previewHeader"
			: "new-horizons.combat.chainLightning.previewHeader");
	auto header = MetaString::createFromRawString(headerTemplate);
	header.replaceTokenRawString("%SPELL", spell->getNameTranslated());
	preview.consoleText = header.toString(&GAME->translator());
	preview.consoleText += "\n";
	for(size_t index = 0; index < preview.recipients.size(); ++index)
	{
		if(index > 0)
			preview.consoleText += " ";
		const auto & recipient = preview.recipients[index];
		preview.consoleText += std::to_string(recipient.hopNumber) + ":";
		if(naturesWrath && recipient.friendly)
			preview.consoleText += "+" + std::to_string(recipient.projectedHealing) + "HP";
		else
			preview.consoleText += std::to_string(recipient.projectedDamage) + "/"
				+ std::to_string(recipient.estimatedKills);
	}
	preview.active = true;
	chainLightningPreview = std::move(preview);
	chainLightningPreviewCacheKey = cacheKey;
}
