/*
 * NewHorizonsDivineRetribution.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "NewHorizonsDivineRetribution.h"
#include "NewHorizonsMetamagicEffects.h"
#include "../bonuses/BonusParameters.h"

#include "CSpell.h"
#include "MagicHitForCast.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsSpellAvailability.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "../battle/Unit.h"
#include "../bonuses/BonusSelector.h"
#include "../bonuses/BonusList.h"
#include "../GameLibrary.h"
#include "../constants/StringConstants.h"
#include "../modding/CModHandler.h"
#include "../modding/IdentifierStorage.h"
#include "../modding/ModScope.h"
#include <stdexcept>
#include <cmath>

namespace newHorizonsDivineRetribution
{
SpellID spellId(const JsonNode & savedRules)
{
	if(!LIBRARY || !LIBRARY->modh)
		throw std::runtime_error("Divine Retribution identity requires an initialized library");
	const auto id = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "spell",
		"new-horizons:divineRetribution", true);
	if(id)
		return SpellID(*id);
	const bool legacy = savedRules.isNull() || (savedRules.isStruct() && savedRules.Struct().empty());
	const bool moduleLoaded = vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE);
	if(!legacy || moduleLoaded)
		throw std::runtime_error("Divine Retribution identity is missing required New Horizons content");
	return SpellID();
}

std::optional<int32_t> capturedPayoutRatioBasisPoints(const Bonus & marker)
{
	const auto parameters = marker.parameters ? marker.parameters->toJsonNode() : JsonNode{};
	if(!parameters.isStruct() || !parameters.Struct().contains("payoutRatioBasisPoints"))
		return std::nullopt;
	const auto & ratio = parameters["payoutRatioBasisPoints"];
	if(ratio.getType() != JsonNode::JsonType::DATA_INTEGER || ratio.Integer() < 3000 || ratio.Integer() > 6900)
		throw std::runtime_error("Invalid captured Divine Retribution payout ratio");
	return static_cast<int32_t>(ratio.Integer());
}

void canonicalizeScriptPayoutRatio(Bonus & marker)
{
	if(marker.type != BonusType::DIVINE_RETRIBUTION && marker.type != BonusType::DIVINE_RETRIBUTION_JUDGED)
		return;
	auto parameters = marker.parameters ? marker.parameters->toJsonNode() : JsonNode{};
	if(!parameters.isStruct() || !parameters.Struct().contains("payoutRatioBasisPoints"))
		return; // Preserve the actual absent historical tuple.
	const auto & ratio = parameters["payoutRatioBasisPoints"];
	if(ratio.getType() != JsonNode::JsonType::DATA_FLOAT)
	{
		(void)capturedPayoutRatioBasisPoints(marker); // Existing typed validation, including malformed presence.
		return;
	}
	// LuaStack represents every Lua number as a JSON double. Canonicalize only
	// this producer's exact integral scalar, never the native/save reader.
	const auto number = ratio.Float();
	if(!std::isfinite(number) || std::floor(number) != number || number < 3000 || number > 6900)
		throw std::runtime_error("Invalid scripted Divine Retribution payout ratio");
	parameters["payoutRatioBasisPoints"] = JsonNode{};
	parameters["payoutRatioBasisPoints"].Integer() = static_cast<int32_t>(number);
	auto canonical = marker;
	canonical.parameters = std::make_shared<BonusParameters>(parameters);
	(void)capturedPayoutRatioBasisPoints(canonical);
	marker.parameters = std::move(canonical.parameters); // Do not mutate a shared source payload.
}

int32_t payoutRatioBasisPoints(const Bonus & marker)
{
	return capturedPayoutRatioBasisPoints(marker).value_or(3000);
}

int64_t recipientDamage(const CBattleInfoCallback & battle,
	const battle::Unit * recipient, int64_t rawPayout, PlayerColor spellOwner, const JsonNode * capturedOffensive)
{
	if(!recipient || rawPayout <= 0)
		return 0;
	const auto author = newHorizonsMetamagic::storedDamageAuthor(capturedOffensive);
	const auto * state = battle.getBattle();
	const JsonNode absentRules;
	const auto & rules = state ? state->getMagicRules() : absentRules;
	const SpellID spell = spellId(rules);
	if(!state || !spell.hasValue() || !newHorizonsMagic::rulesActive(rules)
		|| rules["rulesetVersion"].Integer() != newHorizonsMagic::SCHOOL_RANK_POWER_COEFFICIENT_RULESET_VERSION
		|| !newHorizonsMagic::spellAllowedBySavedRoster(rules, spell))
		return newHorizonsMetamagic::deferredSpellDamage(rawPayout, capturedOffensive, author, battle, recipient, spellOwner);
	// A delayed judgment is not another cast. Its cap already captures the
	// original SP scaling; do not synthesize a caster or apply that scaling again.
	auto hit = resistance::magicHitForDelayed(battle, *spell.toSpell(), capturedOffensive, *recipient);
	const auto ordinary = spell.toSpell()->adjustRawDamage(nullptr, recipient, rawPayout, 0,
		battle.battleGetHoldTheLineMagicalReductionBasisPoints(recipient), 100,
		battle.battleUsesNewHorizonsMultiplicativeMDR(), true, false,
		battle.battleGetPerkMagicalReductionBasisPoints(recipient), {}, hit ? &*hit : nullptr);
	return newHorizonsMetamagic::deferredSpellDamage(ordinary, capturedOffensive, author, battle, recipient, spellOwner, hit.has_value());
}

std::vector<Judgment> judgments(const CBattleInfoCallback & battle, const battle::Unit * attacker,
	const battle::Unit * protectedUnit, int64_t actualHpDamage)
{
	std::vector<Judgment> result;
	if(actualHpDamage <= 0 || !attacker || !protectedUnit || attacker->unitSide() == protectedUnit->unitSide())
		return result;

	const SpellID spell = spellId(battle.getBattle()->getMagicRules());
	if(!spell.hasValue())
		return result;

	const auto protections = protectedUnit->getBonuses(Selector::type()(BonusType::DIVINE_RETRIBUTION));
	if(!protections || protections->empty())
		return result;

	const auto protectedUnitId = static_cast<int32_t>(protectedUnit->unitId());
	const auto protectedSubtype = BonusSubtypeID(BonusCustomSubtype(protectedUnitId));
	const auto round = battle.battleGetRound();

	for(const auto & protection : *protections)
	{
		if(!protection || protection->source != BonusSource::SPELL_EFFECT
			|| protection->sid.as<SpellID>() != spell || protection->turnsRemain <= 0 || protection->val <= 0)
			continue;

		int32_t retributionistPercent = 100;
		if(protection->parameters)
		{
			try
			{
				const auto parameters = protection->parameters->toCustom<JsonNode>();
				retributionistPercent = static_cast<int32_t>(parameters["retributionistPercent"].Integer());
			}
			catch(const std::exception &)
			{
				// Legacy or malformed markers retain the unmodified payout.
			}
		}
		if(retributionistPercent != 120)
			retributionistPercent = 100;

		const auto existing = attacker->getBonuses(Selector::source(BonusSource::SPELL_EFFECT,
			BonusSourceID(spell)).And(Selector::typeSubtype(BonusType::DIVINE_RETRIBUTION_JUDGED,
				protectedSubtype)));
		int64_t accumulatedDamage = actualHpDamage;
		std::vector<Bonus> removed;
		if(existing)
		{
			for(const auto & judgment : *existing)
			{
				if(!judgment)
					continue;
				removed.emplace_back(*judgment);
				if(judgment->parameters)
				{
					try
					{
						const auto previous = judgment->parameters->toCustom<JsonNode>();
						if(previous["round"].Integer() == round)
						{
							const auto previousDamage = std::max<int64_t>(0, previous["actualHpDamage"].Integer());
							if(previousDamage > std::numeric_limits<int64_t>::max() - accumulatedDamage)
								accumulatedDamage = std::numeric_limits<int64_t>::max();
							else
								accumulatedDamage += previousDamage;
						}
					}
					catch(const std::exception &)
					{
						// An unreadable marker starts a fresh per-round accumulator.
					}
				}
			}
		}

		JsonNode parameters;
		parameters["round"].Integer() = round;
		parameters["protectedUnitId"].Integer() = protectedUnitId;
		parameters["actualHpDamage"].Integer() = accumulatedDamage;
		parameters["rawCap"].Integer() = protection->val;
		parameters["retributionistPercent"].Integer() = retributionistPercent;
		if(protection->parameters)
		{
			const auto original = protection->parameters->toJsonNode();
			if(!original["mdrPenetration"].isNull()) parameters["mdrPenetration"] = original["mdrPenetration"];
		}
		if(const auto ratio = capturedPayoutRatioBasisPoints(*protection))
			parameters["payoutRatioBasisPoints"].Integer() = *ratio;

		Bonus judgment(BonusDuration::N_TURNS, BonusType::DIVINE_RETRIBUTION_JUDGED,
			BonusSource::SPELL_EFFECT, 1, BonusSourceID(spell), protectedSubtype);
		judgment.turnsRemain = 1;
		judgment.spellCasterOwner = protection->spellCasterOwner;
		judgment.parameters = std::make_shared<BonusParameters>(parameters);

		result.push_back({std::move(removed), std::move(judgment)});
	}
	return result;
}
}
