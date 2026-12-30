/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../entities/hero/NewHorizonsDungeonSpecialties.h"
#include "RecipientSpellEffectPreview.h"
#include "CSpell.h"
#include "ISpellMechanics.h"
#include "NewHorizonsMagic.h"
#include "NewHorizonsSpellAvailability.h"
#include "../mapObjects/CGHeroInstance.h"
#include <algorithm>
#include <limits>
#include "NewHorizonsTimedMagnitudes.h"
#include "../battle/CBattleInfoCallback.h"
#include "../battle/IBattleState.h"
#include "NewHorizonsTimedStatusPlan.h"
#include "RecipientTimedSpellEffectPreview.h"
#include "../battle/Unit.h"
#include "../battle/NewHorizonsFocusMagic.h"
#include "NewHorizonsSorceryRevision.h"
#include "SpellBonusProvenance.h"

namespace newHorizonsMagic
{
namespace
{
RecipientSpellEffectPreview recipientQuantity(const std::string & label, int64_t value, int32_t scale = 1)
{
	return {{"new-horizons.spellbook.effect." + label,
		"new-horizons.spellbook.effect." + label + ".short",
		SpellEffectPreview::Quantity{value, scale, "new-horizons.spellbook.unit.number"}, {}, {}}, {}};
}
}

std::optional<int32_t> scriptedRoundStatusDuration(const spells::Mechanics & mechanics)
{
	if(!mechanics.battle() || !mechanics.battle()->getBattle())
		return std::nullopt;
	const auto * family = effectSpellForCast(mechanics);
	if(!family)
		return std::nullopt;
	const auto & key = family->getJsonKey();
	if(key == "new-horizons:hexOfPain" || key == "new-horizons:hydrasVitality")
		return mechanics.adjustEffectDuration(3);
	if(key == "new-horizons:soulChain")
		return mechanics.adjustEffectDuration(2);
	return std::nullopt;
}

std::optional<RecipientSpellEffectPreview> recipientSpellEffectPreview(
	const spells::Mechanics & mechanics, const battle::Unit * recipient)
{
	if(!mechanics.battle() || !mechanics.battle()->getBattle())
		return std::nullopt;
	const auto * family = effectSpellForCast(mechanics);
	if(!recipient || !family || !mechanics.usesNewHorizonsMagicV3())
		return std::nullopt;
	const auto & key = family->getJsonKey();
	std::optional<RecipientSpellEffectPreview> result;
	if(key == "new-horizons:focusMagic")
	{
		const int level = mechanics.getEffectLevel();
		const int ammo = newHorizonsFocusMagic::ammoForRank(level);
		const int attack = newHorizonsSorceryRevision::focusRangedAttack(
			mechanics.getHeroCaster(), family->getId(), level);
		bool alreadyMagicShot = false;
		for(const auto bonuses = recipient->getBonusesOfType(BonusType::MAGIC_SHOT); const auto & bonus : *bonuses)
			if(!newHorizonsFocusMagic::isEnchantmentRecord(*bonus)) alreadyMagicShot = true;
		result = recipientQuantity(alreadyMagicShot ? "focusShooter" : "focusConverted", ammo);
		result->effect.secondary = SpellEffectPreview::Quantity{
			attack, 1, "new-horizons.spellbook.unit.number"};
	}
	else if(key == "new-horizons:hexOfPain")
	{
		result = recipientQuantity("hex", mechanics.adjustMetamagicMagnitude(mechanics.getHexOfPainFlatDamage(), recipient));
		result->effect.secondary = SpellEffectPreview::Quantity{
			mechanics.getRecipientHexOfPainDamageSharePercent(recipient), 1, "new-horizons.spellbook.unit.number"};
		result->effect.qualificationKey = "new-horizons.spellbook.hexTrigger";
	}
	else if(key == "new-horizons:soulChain")
	{
		const int64_t base = mechanics.getRecipientSoulChainEchoBasisPoints(recipient);
		const int growth = newHorizonsHeroes::soulBinderEchoPercent(mechanics.getHeroCaster());
		result = recipientQuantity("soulChain", growth == 0 ? base : base * (100 + growth), growth == 0 ? 100 : 10000);
	}
	else if(key == "new-horizons:guardianSpirit")
		result = recipientQuantity("restorationPool", mechanics.getGuardianSpiritHitPoints(recipient));
	else if(key == "new-horizons:frailty")
		result = recipientQuantity("frailty", mechanics.getRecipientFrailtyPlan(recipient).totalBasisPoints, 100);
	else if(key == "new-horizons:hydrasVitality")
		result = recipientQuantity("hydra", mechanics.adjustMetamagicMagnitude(
			std::clamp<int64_t>(mechanics.getEffectValue(), 25'000'000, 50'000'000), recipient), 1'000'000);
	else if(key == "new-horizons:divineRetribution")
	{
		const auto * hero = mechanics.getHeroCaster();
		const int rider = hero && hero->hasActivePerk("new-horizons:lightMagic", "new-horizons:lightMagic.retributionist") ? 120 : 100;
		result = recipientQuantity("divineReflection", divineRetributionPayout(std::numeric_limits<int64_t>::max(),
			mechanics.getRecipientDivineRetributionCap(recipient), rider,
			mechanics.getRecipientDivineRetributionPayoutBasisPoints(recipient).value_or(3000)));
	}
	if(result)
		if(const auto ordinary = scriptedRoundStatusDuration(mechanics))
		{
			const auto rounds = mechanics.adjustMetamagicDuration(*ordinary, recipient);
			if(rounds > 0)
			{
				if(key == "new-horizons:hydrasVitality")
				{
					Bonus incoming;
					incoming.type = BonusType::STACK_HEALTH;
					incoming.valType = BonusValueType::INDEPENDENT_MAX;
					result->durationRounds = refreshedTimedStatusDuration(mechanics, *recipient, incoming, rounds);
				}
				else // Hex and Soul explicitly remove old local status first; Soul's rounds meet Magic Resistance.
					result->durationRounds = spells::resistedCastRounds(mechanics, *mechanics.battle(), *recipient, key, rounds);
			}
		}
	return result ? result : recipientTimedSpellEffectPreview(mechanics, *recipient);
}
}
